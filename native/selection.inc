@interface BCSelection ()
@property pid_t pid;
@property id element, range, window;
@end

@implementation BCSelection
- (BOOL)replaceable { return self.range && self.window; }
@end

static id bc_parameter(AXUIElementRef el, CFStringRef attribute, id parameter) {
    CFTypeRef value = NULL;
    if (AXUIElementCopyParameterizedAttributeValue(el,attribute,(__bridge CFTypeRef)parameter,&value)) return nil;
    return CFBridgingRelease(value);
}

BCSelection *bc_selection(pid_t pid) {
    if (pid <= 0 || pid == getpid() || !bloodcast_can_paste()) return nil;
    AXUIElementRef app = AXUIElementCreateApplication(pid);
    AXUIElementSetMessagingTimeout(app,0.3);
    id field = bc_attribute(app,kAXFocusedUIElementAttribute);
    id window = bc_attribute(app,kAXFocusedWindowAttribute);
    CFRelease(app);
    if (!field || CFGetTypeID((__bridge CFTypeRef)field) != AXUIElementGetTypeID()) return nil;
    AXUIElementRef el = (__bridge AXUIElementRef)field;
    AXUIElementSetMessagingTimeout(el,0.3);
    if ([bc_attribute(el,kAXSubroleAttribute) isEqual:@"AXSecureTextField"] ||
        [bc_attribute(el,CFSTR("AXProtectedContent")) isEqual:@YES]) return nil;
    id range = bc_attribute(el,kAXSelectedTextRangeAttribute);
    CFRange span;
    BOOL ranged = range && CFGetTypeID((__bridge CFTypeRef)range) == AXValueGetTypeID() &&
        AXValueGetValue((__bridge AXValueRef)range,kAXValueCFRangeType,&span);
    if (ranged && (span.location < 0 || span.length <= 0)) return nil;
    NSString *text = bc_attribute(el,kAXSelectedTextAttribute);
    if (ranged && (!text || [text isEqual:@""]) && span.length <= 16000)
        text = bc_parameter(el,kAXStringForRangeParameterizedAttribute,range);
    if (![text isKindOfClass:NSString.class] || !text.length) return nil;
    BCSelection *s = [BCSelection new];
    s.pid = pid;
    s.window = window;
    s.element = field;
    s.text = text;
    if (ranged) {
        s.range = [NSValue valueWithRange:NSMakeRange(span.location,span.length)];
    }
    return s;
}

static BOOL bc_same_selection(BCSelection *a, BCSelection *b) {
    return a.pid == b.pid && [a.window isEqual:b.window] && [a.element isEqual:b.element] &&
        [a.range isEqual:b.range] && [a.text isEqual:b.text];
}

BOOL bc_replace_selection(BCSelection *source, NSString *text) {
    BCSelection *current = bc_selection(source.pid);
    return bc_same_selection(source,current) &&
        AXUIElementSetAttributeValue((__bridge AXUIElementRef)current.element,kAXSelectedTextAttribute,
                                     (__bridge CFStringRef)text) == kAXErrorSuccess;
}
