// The AX coordinate origin is the top left of the primary screen, even for displays above it.
static CGRect bc_screen_rect(NSRect frame, CGFloat primaryHeight) {
    return CGRectMake(NSMinX(frame), primaryHeight - NSMaxY(frame), frame.size.width, frame.size.height);
}

static CGFloat bc_overlap(CGRect a, CGRect b) {
    CGRect overlap = CGRectIntersection(a,b);
    return CGRectIsEmpty(overlap) ? 0 : overlap.size.width * overlap.size.height;
}

static CGRect bc_work_area(CGRect window) {
    NSArray<NSScreen *> *screens = NSScreen.screens;
    CGFloat height = NSMaxY(screens.firstObject.frame);
    NSScreen *best = screens.firstObject;
    CGFloat most = 0;
    for (NSScreen *screen in screens) {
        CGFloat overlap = bc_overlap(window,bc_screen_rect(screen.frame,height));
        if (overlap > most) {
            most = overlap;
            best = screen;
        }
    }
    return bc_screen_rect(best.visibleFrame,height);
}

static id bc_attribute(AXUIElementRef element, CFStringRef key) {
    CFTypeRef value = NULL;
    if (AXUIElementCopyAttributeValue(element,key,&value) != kAXErrorSuccess) return nil;
    return CFBridgingRelease(value);
}

static BOOL bc_read_rect(AXUIElementRef win, CGRect *frame) {
    id pos = bc_attribute(win,kAXPositionAttribute);
    id size = bc_attribute(win,kAXSizeAttribute);
    return pos && size && CFGetTypeID((__bridge CFTypeRef)pos) == AXValueGetTypeID()
        && CFGetTypeID((__bridge CFTypeRef)size) == AXValueGetTypeID()
        && AXValueGetValue((__bridge AXValueRef)pos,kAXValueCGPointType,&frame->origin)
        && AXValueGetValue((__bridge AXValueRef)size,kAXValueCGSizeType,&frame->size)
        && !CGRectIsEmpty(*frame);
}

static BOOL bc_near(CGRect a, CGRect b) {
    return fabs(a.origin.x - b.origin.x) <= 2 && fabs(a.origin.y - b.origin.y) <= 2
        && fabs(a.size.width - b.size.width) <= 2 && fabs(a.size.height - b.size.height) <= 2;
}

@interface BCWindowPlacement : NSObject
@property id window;
@property CGRect original, applied, area;
@property NSString *command;
@property NSUInteger count;
@end
@implementation BCWindowPlacement
@end

// Keep a bounded, in-memory undo history. AX elements distinguish windows of the same process.
static NSMutableArray<BCWindowPlacement *> *bc_placements;
@interface BCWindowRequest ()
@property id window;
@property CGRect frame;
@end

@implementation BCWindowRequest
@end

static BCWindowPlacement *bc_history(id window, CGRect frame, CGRect area) {
    for (BCWindowPlacement *record in bc_placements) {
        if ([record.window isEqual:window]) {
            if (CGRectEqualToRect(area,record.area) && bc_near(frame,record.applied)) return record;
            return nil;
        }
    }
    return nil;
}

static void bc_remember(id window, CGRect before, CGRect applied, CGRect area) {
    if (!bc_placements) bc_placements = [NSMutableArray array];
    BCWindowPlacement *record = bc_history(window,before,area);
    for (BCWindowPlacement *saved in bc_placements.copy)
        if ([saved.window isEqual:window]) [bc_placements removeObject:saved];
    if (!record) {
        record = [BCWindowPlacement new];
        record.window = window;
        record.original = before;
        record.area = area;
    }
    record.applied = applied;
    [bc_placements addObject:record];
    if (bc_placements.count > 32) [bc_placements removeObjectAtIndex:0];
}

// A queued command must still refer to the window focused when the user pressed the shortcut.
int bc_capture(BCWindowRequest *request) {
    if (g_target <= 0 || g_target == getpid()) return 0;
    NSRunningApplication *app = [NSRunningApplication runningApplicationWithProcessIdentifier:g_target];
    pid_t front = NSWorkspace.sharedWorkspace.frontmostApplication.processIdentifier;
    if (!app || app.terminated || (front != getpid() && front != g_target)) return 0;
    if (!bloodcast_can_paste()) return 3;
    AXUIElementRef target = AXUIElementCreateApplication(g_target);
    AXUIElementSetMessagingTimeout(target,0.3);
    id window = bc_attribute(target,kAXFocusedWindowAttribute);
    CFRelease(target);
    if (!window || CFGetTypeID((__bridge CFTypeRef)window) != AXUIElementGetTypeID()) return 0;
    AXUIElementRef win = (__bridge AXUIElementRef)window;
    AXUIElementSetMessagingTimeout(win,0.3);
    Boolean movable = false, resizable = false;
    CGRect frame;
    if ([bc_attribute(win,CFSTR("AXFullScreen")) isEqual:@YES] ||
        [bc_attribute(win,kAXMinimizedAttribute) isEqual:@YES] ||
        AXUIElementIsAttributeSettable(win,kAXPositionAttribute,&movable) || !movable ||
        AXUIElementIsAttributeSettable(win,kAXSizeAttribute,&resizable) || !resizable ||
        !bc_read_rect(win,&frame)) return 0;
    CGRect area = bc_work_area(frame);
    if (CGRectIsEmpty(area)) return 0;
    if (request.window && ![request.window isEqual:window]) return 0;
    request.window = window;
    request.frame = frame;
    request.area = area;
    BCWindowPlacement *record = bc_history(window,frame,area);
    request.repeat = record && record == bc_placements.lastObject && [record.command isEqual:request.command] ? record.count : 0;
    return 1;
}

static BOOL bc_write_ax(AXUIElementRef win, CFStringRef key, AXValueType type, const void *value) {
    AXValueRef attr = AXValueCreate(type,value);
    if (!attr) return NO;
    AXError error = AXUIElementSetAttributeValue(win,key,attr);
    CFRelease(attr);
    return error == kAXErrorSuccess;
}

static CGPoint bc_position(CGRect tile, CGSize actual, CGRect area, uint64_t anchor) {
    CGFloat x = tile.origin.x + round((tile.size.width - actual.width) * anchor / 2.0);
    CGFloat y = tile.origin.y + (anchor == 1 ? round((tile.size.height - actual.height) / 2) : 0);
    return CGPointMake(MAX(CGRectGetMinX(area),MIN(x,CGRectGetMaxX(area)-actual.width)),
                       MAX(CGRectGetMinY(area),MIN(y,CGRectGetMaxY(area)-actual.height)));
}

static BOOL bc_place(AXUIElementRef win, BCWindowRequest *request, CGRect tile, uint64_t anchor, CGRect *result) {
    CGRect actual = request.frame;
    for (int attempt = 0; attempt < 2; attempt++) {
        if (!CGSizeEqualToSize(actual.size,tile.size)) {
            if (!bc_write_ax(win,kAXSizeAttribute,kAXValueCGSizeType,&tile.size) || !bc_read_rect(win,&actual)) return NO;
        }
        // An app can enforce its own minimum width. Keep its actual frame aligned to the chosen edge.
        CGPoint origin = bc_position(tile,actual.size,request.area,anchor);
        if (CGPointEqualToPoint(actual.origin,origin)) break;
        if (!bc_write_ax(win,kAXPositionAttribute,kAXValueCGPointType,&origin) || !bc_read_rect(win,&actual)) return NO;
        // A move away from the Dock can lift an earlier constraint on size.
        if (CGSizeEqualToSize(actual.size,tile.size)) break;
    }
    *result = actual;
    CGRect aligned = {bc_position(tile,actual.size,request.area,anchor),actual.size};
    return bc_near(actual,aligned);
}

NSString *bc_apply_window(BCWindowRequest *request, BCWindowAction action) {
    CGRect area = request.area, before = request.frame;
    NSUInteger repeat = request.repeat;
    if (bc_capture(request) != 1 || !CGRectEqualToRect(area,request.area)
        || !bc_near(before,request.frame) || repeat != request.repeat)
        return @"The focused window changed";
    id window = request.window;
    AXUIElementRef win = (__bridge AXUIElementRef)window;
    BCWindowPlacement *restore = nil;
    CGRect tile;
    if (action.restore) {
        restore = bc_history(window,before,area);
        if (!restore) return @"No saved position for this window";
        tile = restore.original;
    } else {
        tile = CGRectOffset(action.frame, area.origin.x, area.origin.y);
    }
    CGRect actual;
    if (!bc_place(win,request,tile,action.anchor,&actual)) {
        if (bc_read_rect(win,&actual) && !bc_near(actual,before)) {
            bc_write_ax(win,kAXPositionAttribute,kAXValueCGPointType,&before.origin);
            bc_write_ax(win,kAXSizeAttribute,kAXValueCGSizeType,&before.size);
        }
        return @"Could not move or resize this window";
    }
    if (restore) [bc_placements removeObject:restore];
    else {
        bc_remember(window,before,actual,area);
        bc_placements.lastObject.command = request.command;
        bc_placements.lastObject.count = repeat + 1;
    }
    return nil;
}
