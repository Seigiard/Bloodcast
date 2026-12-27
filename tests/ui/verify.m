#import <AppKit/AppKit.h>

static BOOL onDesktop(pid_t pid) {
    if (NSWorkspace.sharedWorkspace.frontmostApplication.processIdentifier == pid) return YES;
    NSArray *windows = CFBridgingRelease(CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly, kCGNullWindowID));
    if (!windows) return YES;
    for (NSDictionary *window in windows)
        if ([window[(__bridge NSString *)kCGWindowOwnerPID] intValue] == pid) return YES;
    return NO;
}

static BOOL checkFrames(NSString *dir) {
    NSArray *names = [NSFileManager.defaultManager contentsOfDirectoryAtPath:dir error:nil];
    if (names.count != 25) {
        fprintf(stderr, "Expected 25 UI frames, got %lu\n", (unsigned long)names.count);
        return NO;
    }
    NSData *previous = nil;
    for (NSString *name in [names sortedArrayUsingSelector:@selector(compare:)]) @autoreleasepool {
        NSData *bytes = [NSData dataWithContentsOfFile:[dir stringByAppendingPathComponent:name]];
        // The About page is intentionally visited twice through different routes.
        if ([bytes isEqual:previous] && ![name isEqual:@"21-about-from-menu.png"]) {
            fprintf(stderr, "Unchanged frame: %s\n", name.UTF8String);
            return NO;
        }
        previous = bytes;
        NSBitmapImageRep *image = bytes ? [NSBitmapImageRep imageRepWithData:bytes] : nil;
        BOOL settings = name.integerValue >= 10 && name.integerValue <= 21;
        if (![name.pathExtension isEqual:@"png"] || [name hasSuffix:@"-window.png"] ||
            image.samplesPerPixel < 1 || image.samplesPerPixel > 5 ||
            image.pixelsWide != (settings ? 1432 : 1520) || image.pixelsHigh != (settings ? 880 : 1000)) {
            fprintf(stderr, "Missing or wrong-sized Retina frame: %s\n", name.UTF8String);
            return NO;
        }
        // An empty Metal target can still be a valid PNG.
        NSUInteger first[5], pixel[5];
        [image getPixel:first atX:0 y:0];
        BOOL content = NO;
        for (NSInteger y = 0; y < image.pixelsHigh && !content; y += 16) {
            for (NSInteger x = 0; x < image.pixelsWide; x += 16) {
                [image getPixel:pixel atX:x y:y];
                if (memcmp(first, pixel, image.samplesPerPixel * sizeof(NSUInteger))) {
                    content = YES;
                    break;
                }
            }
        }
        if (!content) {
            fprintf(stderr, "Blank frame: %s\n", name.UTF8String);
            return NO;
        }
    }
    return YES;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc != 3) return 2;
        NSTask *task = [NSTask new];
        task.executableURL = [NSURL fileURLWithPath:@(argv[1])];
        NSError *error;
        if (![task launchAndReturnError:&error]) {
            fprintf(stderr, "%s\n", error.localizedDescription.UTF8String);
            return 1;
        }
        double deadline = NSProcessInfo.processInfo.systemUptime + 90;
        while (task.running) @autoreleasepool {
            BOOL timeout = NSProcessInfo.processInfo.systemUptime >= deadline;
            if (timeout || onDesktop(task.processIdentifier)) {
                fprintf(stderr, "%s\n", timeout ? "UI test timed out" : "Cannot confirm a hidden, inactive test process");
                kill(task.processIdentifier, SIGKILL);
                [task waitUntilExit];
                return 1;
            }
            [NSThread sleepForTimeInterval:0.05];
        }
        [task waitUntilExit];
        if (task.terminationStatus || !checkFrames(@(argv[2]))) return 1;
        puts("Verified 25 rendered frames without a visible test window or focus change to Bloodcast.");
        return 0;
    }
}
