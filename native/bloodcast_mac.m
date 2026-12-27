// The parts of Bloodcast that need macOS directly: Liquid Glass controls, opening things, running
// commands, the clipboard and its privacy marks, pasting, shortcuts, the login item and the screen lock.
//
// Layers, bottom to top: Blood's panel glass, a dark scrim, Blood's Metal view (search field and
// rows), one NSGlassEffectView per control, then Blood's overlay Metal view (control labels). The
// glass therefore bends the rows that scroll beneath it. It never takes clicks.
#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#import <QuartzCore/QuartzCore.h>
#import <ServiceManagement/ServiceManagement.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <crt_externs.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <malloc/malloc.h>
#include <signal.h>
#include <spawn.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/wait.h>

#define MAX_CONTROLS 6

#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 260000
API_AVAILABLE(macos(26.0))
@interface BloodcastGlass : NSGlassEffectView
@end
@implementation BloodcastGlass
- (NSView *)hitTest:(NSPoint)point { (void)point; return nil; }
@end
#endif

static __weak NSView *g_root;
static NSView *g_scrim;
static CAGradientLayer *g_fade;
#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 260000
static BloodcastGlass *g_controls[MAX_CONTROLS] API_AVAILABLE(macos(26.0));
#endif

static NSView *metal_view_in(NSView *root) {
    for (NSView *v in root.subviews) {
        if ([v.className isEqualToString:@"UiMetalView"]) return v;
    }
    return nil;
}

// The palette is the app's one panel; the settings window is an ordinary titled one.
static NSWindow *palette_window(void) {
    if (g_root.window) return g_root.window;
    for (NSWindow *w in NSApp.windows) {
        if ([w isKindOfClass:NSPanel.class] && metal_view_in(w.contentView)) return w;
    }
    return nil;
}

// The newest one: a closed window can stay in the list for a while, and numbers only go up.
static NSWindow *settings_window(void) {
    NSWindow *found = nil;
    for (NSWindow *w in NSApp.windows) {
        if (![w isKindOfClass:NSPanel.class] && metal_view_in(w.contentView) && (!found || w.windowNumber > found.windowNumber)) found = w;
    }
    return found;
}

static NSScreen *pointed_screen(void) {
    NSPoint at = NSEvent.mouseLocation;
    for (NSScreen *s in NSScreen.screens) if (NSMouseInRect(at, s.frame, NO)) return s;
    return NSScreen.mainScreen;
}

#include "utf8.h"

// Fades the bottom `fade_h` points of the row layer, so rows dissolve beneath the footer.
static void sync_fade(NSView *metal, float fade_h) {
    CGFloat h = metal.bounds.size.height;
    if (!(h > 0.0)) return;
    if (!g_fade) {
        g_fade = [CAGradientLayer layer];
        g_fade.colors = @[(id)NSColor.blackColor.CGColor, (id)NSColor.blackColor.CGColor,
                          (id)[NSColor colorWithWhite:0.0 alpha:0.12].CGColor];
    }
    bool top_down = metal.layer.contentsAreFlipped || metal.isFlipped;
    g_fade.startPoint = CGPointMake(0.5, top_down ? 0.0 : 1.0);
    g_fade.endPoint = CGPointMake(0.5, top_down ? 1.0 : 0.0);
    g_fade.locations = @[@0.0, @(1.0 - fade_h / h), @1.0];
    if (!CGRectEqualToRect(g_fade.frame, metal.layer.bounds)) g_fade.frame = metal.layer.bounds;
    if (metal.layer.mask != g_fade) metal.layer.mask = g_fade;
}

// Lays the scrim (black at `scrim_alpha`), the bottom fade, and one glass control for each
// (x, y, w, h, corner radius) in `rects`, in points from the window's top left. A control with no
// size is hidden. Returns 1, or 0 when native glass is unavailable.
uint64_t bloodcast_glass_sync(float scrim_alpha, float fade_h, const float *rects, size_t count) {
    if (![NSThread isMainThread]) return 0;
#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 260000
    if (@available(macOS 26.0, *)) {
        NSView *root = g_root;
        NSView *metal = root ? metal_view_in(root) : nil;
        if (!metal) {
            root = palette_window().contentView;
            metal = root ? metal_view_in(root) : nil;
            if (!metal) return 0;
            g_root = root;
            [g_scrim removeFromSuperview];
            g_scrim = nil;
            for (int i = 0; i < MAX_CONTROLS; i++) { [g_controls[i] removeFromSuperview]; g_controls[i] = nil; }
        }
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        if (!g_scrim) {
            g_scrim = [[NSView alloc] initWithFrame:root.bounds];
            g_scrim.wantsLayer = YES;
            g_scrim.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
            [root addSubview:g_scrim positioned:NSWindowBelow relativeTo:metal];
        }
        g_scrim.layer.backgroundColor = [NSColor colorWithSRGBRed:0.055 green:0.043 blue:0.045 alpha:scrim_alpha].CGColor;
        sync_fade(metal, fade_h);
        size_t n = count / 5;
        for (size_t i = 0; i < MAX_CONTROLS; i++) {
            const float *r = rects + i * 5;
            if (i >= n || !(r[2] > 0.0f) || !(r[3] > 0.0f)) { g_controls[i].hidden = YES; continue; }
            CGFloat y = root.isFlipped ? r[1] : root.bounds.size.height - r[1] - r[3];
            NSRect frame = NSMakeRect(r[0], y, r[2], r[3]);
            BloodcastGlass *g = g_controls[i];
            if (!g) {
                g = [[BloodcastGlass alloc] initWithFrame:frame];
                g.style = NSGlassEffectViewStyleRegular;
                g.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
                [root addSubview:g positioned:NSWindowAbove relativeTo:metal];
                g_controls[i] = g;
            }
            g.hidden = NO;
            g.cornerRadius = r[4];
            if (!NSEqualRects(g.frame, frame)) g.frame = frame;
        }
        [CATransaction commit];
        return 1;
    }
#endif
    return 0;
}

// Blood's loop has no autorelease pool of its own, so what AppKit hands out would stay until Bloodcast quits.
// Called once at the start of every turn, this lets go of the turn before. These two calls are what
// @autoreleasepool compiles to.
extern void *objc_autoreleasePoolPush(void);
extern void objc_autoreleasePoolPop(void *pool);

void bloodcast_turn(void) {
    static void *pool;
    if (pool) objc_autoreleasePoolPop(pool);
    pool = objc_autoreleasePoolPush();
}

// Gives back the memory of the hidden palette's frames, up to five pictures of the whole window, or with
// `rest` 0 makes room for them again before the next one is drawn. A Metal layer lets go of its frames when
// its size changes, and ignores an empty size.
void bloodcast_rest(uint64_t rest) {
    @autoreleasepool {
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        for (NSView *v in palette_window().contentView.subviews) {
            if (![v.layer isKindOfClass:CAMetalLayer.class]) continue;
            CAMetalLayer *layer = (CAMetalLayer *)v.layer;
            CGFloat scale = layer.contentsScale;
            CGSize full = CGSizeMake(round(v.bounds.size.width * scale), round(v.bounds.size.height * scale));
            layer.drawableSize = rest || full.width < 1.0 || full.height < 1.0 ? CGSizeMake(1.0, 1.0) : full;
        }
        [CATransaction commit];
    }
    if (rest) malloc_zone_pressure_relief(NULL, 0);
}

// The settings window has one size, sits in the middle of the display the pointer is on, and can be
// moved by its empty parts. Returns 0 when it is not open.
uint64_t bloodcast_settle_settings(void) {
    NSWindow *w = settings_window();
    if (!w) return 0;
    w.styleMask &= ~(NSWindowStyleMaskResizable | NSWindowStyleMaskMiniaturizable);
    // Blood gives a titled window a solid ground, and glass has nothing to show in front of one.
    w.opaque = NO;
    w.backgroundColor = NSColor.clearColor;
    w.collectionBehavior = NSWindowCollectionBehaviorMoveToActiveSpace | NSWindowCollectionBehaviorFullScreenNone;
    [w standardWindowButton:NSWindowZoomButton].enabled = NO;
    NSRect room = pointed_screen().visibleFrame, f = w.frame;
    [w setFrameOrigin:NSMakePoint(round(NSMidX(room) - f.size.width / 2), round(NSMidY(room) - f.size.height / 2))];
    return 1;
}

// Writes the bundle paths of running apps, one per line. Returns the byte count.
uint64_t bloodcast_running_apps(uint8_t *out, size_t cap) {
    NSMutableString *all = [NSMutableString string];
    for (NSRunningApplication *app in NSWorkspace.sharedWorkspace.runningApplications) {
        NSString *path = app.bundleURL.path;
        if (path && app.activationPolicy == NSApplicationActivationPolicyRegular) [all appendFormat:@"%@\n", path];
    }
    return put_text(all, out, cap);
}

// How far local time is ahead of UTC, in seconds.
int64_t bloodcast_utc_offset(void) { return (int64_t)NSTimeZone.localTimeZone.secondsFromGMT; }

// Asks the running app at `path` to quit; it can still show its save sheet. macOS may report another
// path for an app than the one it was found under, so its identifier counts too, but never its name
// alone: another app can share that. Returns how many instances were asked.
uint64_t bloodcast_quit_app(const uint8_t *path, size_t len) {
    NSString *p = text_of(path, len).stringByResolvingSymlinksInPath;
    if (!p.length) return 0;
    NSString *identifier = [NSBundle bundleWithPath:p].bundleIdentifier;
    uint64_t n = 0;
    for (NSRunningApplication *app in NSWorkspace.sharedWorkspace.runningApplications) {
        if (app.activationPolicy != NSApplicationActivationPolicyRegular) continue;
        NSString *at = app.bundleURL.path.stringByResolvingSymlinksInPath;
        bool same = [at isEqualToString:p] || (identifier && [app.bundleIdentifier isEqualToString:identifier]
                                               && [at.lastPathComponent isEqualToString:p.lastPathComponent]);
        if (same && [app terminate]) n++;
    }
    return n;
}

// Selects a file in Finder. Returns 0 when it is gone.
uint64_t bloodcast_reveal(const uint8_t *path, size_t len) {
    NSString *s = text_of(path, len);
    if (!s.length || ![NSFileManager.defaultManager fileExistsAtPath:s]) return 0;
    [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[[NSURL fileURLWithPath:s]]];
    return 1;
}

// Runs that went wrong and that nobody has asked about yet, as run number * 256 + exit code. Only the
// main thread touches them.
#define MAX_FAILURES 16
static uint64_t g_failures[MAX_FAILURES];
static size_t g_failure_count;
static uint64_t g_runs;

static void note_failure(uint64_t run, int code) {
    if (g_failure_count < MAX_FAILURES) g_failures[g_failure_count++] = run * 256 + (uint64_t)(code & 255);
}

// The next run that went wrong, or 0.
uint64_t bloodcast_run_failure(void) {
    if (g_failure_count == 0) return 0;
    uint64_t first = g_failures[0];
    memmove(g_failures, g_failures + 1, --g_failure_count * sizeof *g_failures);
    return first;
}

// Opens a file, folder or app when `what` is an absolute path, else a link, and `as_text` in the user's
// text editor. This goes on in the background: it returns a run number at once, or 0 when the file is
// gone or no app takes such links.
uint64_t bloodcast_open(uint64_t as_text, const uint8_t *what, size_t len) {
    NSString *s = text_of(what, len);
    if (!s.length) return 0;
    NSWorkspace *ws = NSWorkspace.sharedWorkspace;
    NSURL *url = [s hasPrefix:@"/"] ? [NSURL fileURLWithPath:s] : [NSURL URLWithString:s];
    if (!url) return 0;
    if (url.isFileURL ? ![NSFileManager.defaultManager fileExistsAtPath:url.path] : ![ws URLForApplicationToOpenURL:url]) return 0;
    uint64_t run = ++g_runs;
    void (^done)(NSRunningApplication *, NSError *) = ^(NSRunningApplication *app, NSError *error) {
        (void)app;
        if (error) dispatch_async(dispatch_get_main_queue(), ^{ note_failure(run, 1); });
    };
    NSWorkspaceOpenConfiguration *how = [NSWorkspaceOpenConfiguration configuration];
    NSURL *editor = as_text ? [ws URLForApplicationToOpenContentType:UTTypePlainText] : nil;
    if (editor) [ws openURLs:@[url] withApplicationAtURL:editor configuration:how completionHandler:done];
    else if (url.isFileURL && [url.pathExtension isEqualToString:@"app"]) [ws openApplicationAtURL:url configuration:how completionHandler:done];
    else [ws openURL:url configuration:how completionHandler:done];
    return run;
}

// Runs `command` through `zsh -lc`, in its own session and without input or output. Returns its run
// number, or 0 when it did not start.
//
// macOS lets a child use its parent's permissions, such as Accessibility. With `own_rights` the child
// gives them up and has to ask for its own. The call for that is private, so it is looked up at run
// time, and without it such a command does not run at all.
uint64_t bloodcast_run(uint64_t own_rights, const uint8_t *command, size_t len) {
    NSString *text = text_of(command, len);
    if (!text.length || memchr(command, 0, len)) return 0;
    int (*disclaim)(posix_spawnattr_t *, int) = NULL;
    if (own_rights) {
        disclaim = (int (*)(posix_spawnattr_t *, int))dlsym(RTLD_DEFAULT, "responsibility_spawnattrs_setdisclaim");
        if (!disclaim) return 0;
    }
    posix_spawnattr_t attr;
    posix_spawn_file_actions_t files;
    if (posix_spawnattr_init(&attr) != 0) return 0;
    if (posix_spawn_file_actions_init(&files) != 0) { posix_spawnattr_destroy(&attr); return 0; }
    sigset_t none, usual;
    sigemptyset(&none);
    sigfillset(&usual);
    sigdelset(&usual, SIGKILL);
    sigdelset(&usual, SIGSTOP);
    short flags = POSIX_SPAWN_SETSID | POSIX_SPAWN_CLOEXEC_DEFAULT | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF;
    char *argv[] = {"zsh", "-lc", (char *)text.UTF8String, NULL};
    pid_t pid = 0;
    int bad = posix_spawnattr_setflags(&attr, flags);
    if (!bad) bad = posix_spawnattr_setsigmask(&attr, &none);
    if (!bad) bad = posix_spawnattr_setsigdefault(&attr, &usual);
    if (!bad && disclaim) bad = disclaim(&attr, 1);
    if (!bad) bad = posix_spawn_file_actions_addopen(&files, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    if (!bad) bad = posix_spawn_file_actions_addopen(&files, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    if (!bad) bad = posix_spawn_file_actions_addopen(&files, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    // Start in the home folder, as a terminal does: the app itself runs in "/". The newer name of this
    // call needs macOS 26.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    if (!bad) bad = posix_spawn_file_actions_addchdir_np(&files, NSHomeDirectory().fileSystemRepresentation);
#pragma clang diagnostic pop
    if (!bad) bad = posix_spawn(&pid, "/bin/zsh", &files, &attr, argv, *_NSGetEnviron());
    posix_spawn_file_actions_destroy(&files);
    posix_spawnattr_destroy(&attr);
    if (bad) return 0;
    uint64_t run = ++g_runs;
    // Collect it when it ends: that prevents zombies and tells whether it worked.
    dispatch_source_t ended = dispatch_source_create(DISPATCH_SOURCE_TYPE_PROC, (uintptr_t)pid, DISPATCH_PROC_EXIT, dispatch_get_main_queue());
    dispatch_source_set_event_handler(ended, ^{
        int status = 0;
        waitpid(pid, &status, 0);
        dispatch_source_cancel(ended);
        int code = WIFSIGNALED(status) ? 128 + WTERMSIG(status) : WEXITSTATUS(status);
        if (code != 0) note_failure(run, code);
    });
    dispatch_resume(ended);
    return run;
}

// The clipboard's change count, negative while its owner marks the content as secret or temporary (the
// nspasteboard.org types password managers set). An app may add its mark a moment after the text, and
// the count stays the same then: only the sign flips.
int64_t bloodcast_clipboard_stamp(void) {
    NSPasteboard *pb = NSPasteboard.generalPasteboard;
    int64_t count = (int64_t)pb.changeCount + 1;
    NSArray *marks = @[@"org.nspasteboard.ConcealedType", @"org.nspasteboard.TransientType",
                       @"org.nspasteboard.AutoGeneratedType", @"com.agilebits.onepassword"];
    return [pb availableTypeFromArray:marks] ? -count : count;
}

// Copies the clipboard's text, for a `stamp` just returned by `bloodcast_clipboard_stamp`. Returns its
// byte count, 0 when there is none or it does not fit, or -1 when the clipboard changed or was marked
// while being read, so that the text may not belong to `stamp`.
int64_t bloodcast_clipboard_text(int64_t stamp, uint8_t *out, size_t cap) {
    @autoreleasepool {
        NSString *text = [NSPasteboard.generalPasteboard stringForType:NSPasteboardTypeString];
        if (bloodcast_clipboard_stamp() != stamp) return -1;
        return (int64_t)put_text(text, out, cap);
    }
}

// Whether macOS refuses to let this app read the clipboard.
uint64_t bloodcast_clipboard_denied(void) {
    if (@available(macOS 15.4, *)) return NSPasteboard.generalPasteboard.accessBehavior == NSPasteboardAccessBehaviorAlwaysDeny;
    return 0;
}

// Locks the screen at once. macOS has no public call for this, so it is looked up at run time. It
// answers 0 when it worked, and starts out from EINVAL. Returns 1 only then.
uint64_t bloodcast_lock_screen(void) {
    void *lib = dlopen("/System/Library/PrivateFrameworks/login.framework/Versions/Current/login", RTLD_LAZY);
    int (*lock)(void) = lib ? (int (*)(void))dlsym(lib, "SACLockScreenImmediate") : NULL;
    return lock && lock() == 0 ? 1 : 0;
}

// Whether Bloodcast opens at login: 0 no, 1 yes, 2 once allowed in System Settings, 3 not possible,
// because it does not run from an app bundle.
uint64_t bloodcast_login_item(void) {
    if (!NSBundle.mainBundle.bundleIdentifier) return 3;
    switch (SMAppService.mainAppService.status) {
        case SMAppServiceStatusEnabled: return 1;
        case SMAppServiceStatusRequiresApproval: return 2;
        default: return 0;
    }
}

// Turns opening at login on or off, and returns the state after it.
uint64_t bloodcast_set_login_item(uint64_t on) {
    uint64_t now = bloodcast_login_item();
    if (now == 3) return now;
    if (on) [SMAppService.mainAppService registerAndReturnError:nil];
    else [SMAppService.mainAppService unregisterAndReturnError:nil];
    now = bloodcast_login_item();
    if (now == 2) [SMAppService openSystemSettingsLoginItems];
    return now;
}

// Whether macOS opened the app at login, when nobody asked to see the palette.
static bool g_at_login;

__attribute__((constructor)) static void watch_launch(void) {
    [NSNotificationCenter.defaultCenter addObserverForName:NSApplicationDidFinishLaunchingNotification object:nil queue:nil usingBlock:^(NSNotification *n) {
        (void)n;
        NSAppleEventDescriptor *e = NSAppleEventManager.sharedAppleEventManager.currentAppleEvent;
        g_at_login = e.eventID == kAEOpenApplication && [e paramDescriptorForKeyword:keyAEPropData].enumCodeValue == keyAELaunchedAsLogInItem;
    }];
}

uint64_t bloodcast_opened_at_login(void) { return g_at_login; }

// When another copy of Bloodcast is running, has it show its palette and returns 1.
uint64_t bloodcast_hand_over(void) {
    NSString *identifier = NSBundle.mainBundle.bundleIdentifier;
    if (!identifier) return 0;
    for (NSRunningApplication *app in [NSRunningApplication runningApplicationsWithBundleIdentifier:identifier]) {
        if (app.processIdentifier == getpid() || app.terminated || !app.bundleURL) continue;
        dispatch_semaphore_t done = dispatch_semaphore_create(0);
        [NSWorkspace.sharedWorkspace openApplicationAtURL:app.bundleURL configuration:[NSWorkspaceOpenConfiguration configuration]
                                        completionHandler:^(NSRunningApplication *a, NSError *e) { (void)a; (void)e; dispatch_semaphore_signal(done); }];
        dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC));
        return 1;
    }
    return 0;
}

// Writes the app's version, or nothing outside an app bundle.
uint64_t bloodcast_app_name(const uint8_t *path, size_t len, uint8_t *out, size_t cap) {
    @autoreleasepool {
        NSString *name = [NSFileManager.defaultManager displayNameAtPath:text_of(path, len)];
        // Finder can be set to show the ending.
        return put_text([name.pathExtension isEqualToString:@"app"] ? name.stringByDeletingPathExtension : name, out, cap);
    }
}

uint64_t bloodcast_version(uint8_t *out, size_t cap) {
    return put_text([NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"], out, cap);
}

// The app that was in front when the palette opened; pasting goes there and nowhere else.
static pid_t g_target;

// Writes the frontmost app's name, or nothing when that is this app. With `remember`, it becomes the
// paste target. Returns the byte count.
uint64_t bloodcast_front_app(uint64_t remember, uint8_t *out, size_t cap) {
    NSRunningApplication *app = NSWorkspace.sharedWorkspace.frontmostApplication;
    if (app.processIdentifier == getpid()) app = nil;
    if (remember) g_target = app ? app.processIdentifier : 0;
    return put_text(app.localizedName, out, cap);
}

// The process the palette was opened over, or 0.
int64_t bloodcast_target(void) { return g_target; }

// macOS 27.3 lets people allow an app to control only some others, and gave the question "which?" these
// names. They are looked up at run time, because releases may be built with an older SDK.
static NSString *ax_name(const char *name) {
    CFStringRef *at = (CFStringRef *)dlsym(RTLD_DEFAULT, name);
    return at ? (__bridge NSString *)*at : nil;
}

// Whether macOS lets Bloodcast control the app with this bundle identifier, or every app for nil.
static bool trusted(NSString *app, bool ask) {
    NSMutableDictionary *options = [@{(__bridge NSString *)kAXTrustedCheckOptionPrompt: @(ask)} mutableCopy];
    NSString *which = ax_name("kAXTrustedCheckOptionTargetBundleIdentifier"), *every = ax_name("kAXTrustedCheckTargetAllApplications");
    if (which && every) options[which] = app ?: every;
    return AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef)options);
}

// Where macOS lets Bloodcast press keys: 0 nowhere, 1 in some apps, 2 in all.
uint64_t bloodcast_paste_rights(void) {
    return trusted(nil, false) ? 2 : AXIsProcessTrusted() ? 1 : 0;
}

// Whether macOS lets Bloodcast press keys in the app remembered by `bloodcast_front_app`.
uint64_t bloodcast_can_paste(void) {
    if (trusted(nil, false)) return 1;
    NSString *app = [NSRunningApplication runningApplicationWithProcessIdentifier:g_target].bundleIdentifier;
    return app && trusted(app, false) ? 1 : 0;
}

// Whether our settings window still has to make room for System Settings.
static bool g_step_aside;

// Once System Settings shows its window, moves ours beside it, on the side with more room, so that what
// to do there stays in sight. Leaves it alone when nothing is covered.
void bloodcast_step_aside(void) {
    NSWindow *ours = settings_window();
    NSRunningApplication *theirs = [NSRunningApplication runningApplicationsWithBundleIdentifier:@"com.apple.systempreferences"].firstObject;
    if (!g_step_aside || !ours || !theirs) return;
    NSArray *all = CFBridgingRelease(CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements, kCGNullWindowID));
    for (NSDictionary *w in all) {
        CGRect r;
        if ([w[(__bridge NSString *)kCGWindowOwnerPID] intValue] != theirs.processIdentifier || [w[(__bridge NSString *)kCGWindowLayer] intValue] != 0) continue;
        if (!CGRectMakeWithDictionaryRepresentation((__bridge CFDictionaryRef)w[(__bridge NSString *)kCGWindowBounds], &r) || r.size.width < 300) continue;
        g_step_aside = false;
        r.origin.y = NSMaxY(NSScreen.screens.firstObject.frame) - CGRectGetMaxY(r);
        NSRect f = ours.frame, room = ours.screen.visibleFrame;
        if (!NSIntersectsRect(f, r) || !NSIntersectsRect(room, r)) return;
        bool left = NSMinX(r) - NSMinX(room) >= NSMaxX(room) - NSMaxX(r);
        f.origin.x = left ? MAX(NSMinX(room), NSMinX(r) - f.size.width - 12) : MIN(NSMaxX(room) - f.size.width, NSMaxX(r) + 12);
        [ours setFrameOrigin:f.origin];
        return;
    }
}

// Asks macOS for that permission and opens its page in System Settings. Since 27.3 macOS shows no
// question of its own: it only offers the app behind the page's + button. Returns 1 then.
uint64_t bloodcast_ask_paste(void) {
    void (^ask)(void) = ^{
        g_step_aside = true;
        trusted(nil, true);
        CGRequestPostEventAccess();
        [NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:@"x-apple.systempreferences:com.apple.preference.security?Privacy_Accessibility"]];
    };
    // A permission given to an older build stays listed but no longer counts, so take it off the list.
    NSString *me = NSBundle.mainBundle.bundleIdentifier;
    NSTask *reset = [NSTask new];
    reset.executableURL = [NSURL fileURLWithPath:@"/usr/bin/tccutil"];
    reset.arguments = @[@"reset", @"Accessibility", me ?: @""];
    reset.standardOutput = reset.standardError = NSFileHandle.fileHandleWithNullDevice;
    reset.terminationHandler = ^(NSTask *t) { (void)t; dispatch_async(dispatch_get_main_queue(), ask); };
    if (!me || bloodcast_paste_rights() || ![reset launchAndReturnError:nil]) ask();
    return ax_name("kAXTrustedCheckTargetAllApplications") ? 1 : 0;
}

// The key that types `ch` in the current keyboard layout, or `fallback` when no key does. Layouts such
// as "Dvorak - QWERTY Command" move their keys while Cmd is held.
static CGKeyCode key_for(UniChar ch, bool cmd, CGKeyCode fallback) {
    TISInputSourceRef source = TISCopyCurrentASCIICapableKeyboardLayoutInputSource();
    CFDataRef data = source ? TISGetInputSourceProperty(source, kTISPropertyUnicodeKeyLayoutData) : NULL;
    CGKeyCode found = fallback;
    if (data) {
        const UCKeyboardLayout *layout = (const UCKeyboardLayout *)CFDataGetBytePtr(data);
        for (CGKeyCode k = 0; k < 50; k++) {
            UInt32 dead = 0;
            UniChar typed[4];
            UniCharCount n = 0;
            OSStatus ok = UCKeyTranslate(layout, k, kUCKeyActionDown, cmd ? (cmdKey >> 8) & 0xFF : 0, LMGetKbdType(),
                                         kUCKeyTranslateNoDeadKeysMask, &dead, 4, &n, typed);
            if (ok == noErr && n == 1 && typed[0] == ch) { found = k; break; }
        }
    }
    if (source) CFRelease(source);
    return found;
}

uint64_t bloodcast_key_code(uint64_t ch, uint64_t cmd, uint64_t fallback) {
    return key_for((UniChar)ch, cmd != 0, (CGKeyCode)fallback);
}

// Whether macOS itself uses a shortcut, such as Cmd+Space for Spotlight. `mods` has Blood's bits: Cmd 1,
// Shift 2, Option 4, Control 8.
uint64_t bloodcast_shortcut_taken(uint64_t code, uint64_t mods) {
    UInt32 want = (mods & 1 ? cmdKey : 0) | (mods & 2 ? shiftKey : 0) | (mods & 4 ? optionKey : 0) | (mods & 8 ? controlKey : 0);
    CFArrayRef list = NULL;
    if (CopySymbolicHotKeys(&list) != noErr || !list) return 0;
    for (NSDictionary *k in (__bridge_transfer NSArray *)list) {
        if (![k[(__bridge NSString *)kHISymbolicHotKeyEnabled] boolValue]) continue;
        UInt32 m = [k[(__bridge NSString *)kHISymbolicHotKeyModifiers] unsignedIntValue] & (cmdKey | shiftKey | optionKey | controlKey);
        if ([k[(__bridge NSString *)kHISymbolicHotKeyCode] unsignedLongLongValue] == code && m == want) return 1;
    }
    return 0;
}

static void press_cmd_v(void) {
    CGKeyCode key = key_for('v', true, kVK_ANSI_V);
    CGEventSourceRef source = CGEventSourceCreate(kCGEventSourceStateCombinedSessionState);
    for (int down = 1; down >= 0; down--) {
        CGEventRef e = CGEventCreateKeyboardEvent(source, key, down == 1);
        if (!e) continue;
        CGEventSetFlags(e, kCGEventFlagMaskCommand);
        // Keys posted lower down do not arrive when only some apps are allowed.
        CGEventPost(kCGSessionEventTap, e);
        CFRelease(e);
    }
    if (source) CFRelease(source);
}

static bool target_in_front(void) {
    return g_target > 0 && NSWorkspace.sharedWorkspace.frontmostApplication.processIdentifier == g_target;
}

// Waits up to half a second for the target to come forward. If another app does instead, nothing is
// pressed, and the text stays on the clipboard.
static void paste_when_ready(int tries) {
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
        if (!target_in_front()) {
            if (tries > 0) paste_when_ready(tries - 1);
            return;
        }
        // Its window needs a moment more to take the keyboard.
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 40 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
            if (target_in_front()) press_cmd_v();
        });
    });
}

// Presses Cmd+V in the app remembered by `bloodcast_front_app`, once the palette has made way for it.
uint64_t bloodcast_paste(void) {
    if (g_target <= 0 || !bloodcast_can_paste()) return 0;
    paste_when_ready(25);
    return 1;
}

static NSPanel *g_tell;

// Says `text` near the bottom of the screen for a moment. It takes neither clicks nor the keyboard, and
// shows while the app is hidden.
void bloodcast_tell(const uint8_t *text, size_t len) {
    @autoreleasepool {
        NSTextField *words = [NSTextField labelWithString:text_of(text, len) ?: @""];
        words.font = [NSFont systemFontOfSize:13 weight:NSFontWeightMedium];
        words.lineBreakMode = NSLineBreakByTruncatingMiddle;
        NSSize fit = words.fittingSize;
        NSRect room = pointed_screen().visibleFrame;
        CGFloat w = MIN(ceil(fit.width), 480), h = ceil(fit.height);
        NSRect f = NSMakeRect(round(NSMidX(room) - w / 2 - 16), NSMinY(room) + 80, w + 32, h + 20);
        NSPanel *panel = [[NSPanel alloc] initWithContentRect:f styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel backing:NSBackingStoreBuffered defer:NO];
        panel.releasedWhenClosed = NO;
        panel.canHide = NO;
        panel.hidesOnDeactivate = NO;
        panel.ignoresMouseEvents = YES;
        panel.opaque = NO;
        panel.backgroundColor = NSColor.clearColor;
        panel.level = NSStatusWindowLevel;
        panel.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorFullScreenAuxiliary | NSWindowCollectionBehaviorIgnoresCycle;
        panel.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
        NSView *back = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, f.size.width, f.size.height)];
        back.wantsLayer = YES;
        back.layer.backgroundColor = [NSColor colorWithWhite:0.11 alpha:0.94].CGColor;
        back.layer.cornerRadius = f.size.height / 2;
        words.frame = NSMakeRect(16, 10, w, h);
        [back addSubview:words];
        panel.contentView = back;
        [g_tell close];
        g_tell = panel;
        [panel orderFrontRegardless];
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
            if (g_tell != panel) return;
            [panel close];
            g_tell = nil;
        });
    }
}

// Icons are drawn here at their exact pixel size, because Blood's own icon path scales app icons from
// 64 pixels in one step and blends edges in linear light, which looks blotchy at 1x.

static double to_linear(double c) { return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }

static CGContextRef bitmap(uint8_t *px, size_t side) {
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef c = CGBitmapContextCreate(px, side, side, 8, side * 4, cs, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);
    return c;
}

static void draw_image(CGContextRef c, NSImage *image, NSRect at) {
    NSGraphicsContext *before = NSGraphicsContext.currentContext;
    NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:c flipped:NO];
    NSGraphicsContext.currentContext.imageInterpolation = NSImageInterpolationHigh;
    [image drawInRect:at fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
    NSGraphicsContext.currentContext = before;
}

// The interface icons, as SVG by name.
static const struct { const char *name, *svg; } k_icons[] = {
    // The bolt of assets/Bloodcast.icon.
    {"bloodcast", "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\" viewBox=\"0 0 16 16\" stroke=\"#000\" stroke-width=\"0.833\" stroke-linejoin=\"round\"><path d=\"M8.772 2.336 L3.183 8.753 C3.014 8.947 3.152 9.25 3.409 9.25 L7.137 9.25 C7.326 9.25 7.467 9.421 7.432 9.606 L6.708 13.41 C6.65 13.711 7.027 13.895 7.228 13.664 L12.817 7.247 C12.986 7.053 12.848 6.75 12.591 6.75 L8.863 6.75 C8.674 6.75 8.533 6.579 8.568 6.394 L9.292 2.59 C9.35 2.289 8.973 2.105 8.772 2.336 Z\"/></svg>"},
    {"back", "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\" viewBox=\"0 0 16 16\" fill=\"none\" stroke=\"#000\" stroke-width=\"1.5\" stroke-linecap=\"round\" stroke-linejoin=\"round\"><path d=\"M9.75 3.25 L5 8 L9.75 12.75\"/></svg>"},
    {"return", "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\" viewBox=\"0 0 16 16\" fill=\"none\" stroke=\"#000\" stroke-width=\"1.7\" stroke-linecap=\"round\" stroke-linejoin=\"round\"><path d=\"M12.75 4 V7.25 a2 2 0 0 1 -2 2 H3.5 M6.25 6.25 L3.25 9.25 l3 3\"/></svg>"},
    {"equals", "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\" viewBox=\"0 0 16 16\" fill=\"none\" stroke=\"#000\" stroke-width=\"1.5\" stroke-linecap=\"round\"><path d=\"M3.5 6 H12.5 M3.5 10 H12.5\"/></svg>"},
    {"choose", "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\" viewBox=\"0 0 16 16\" fill=\"none\" stroke=\"#000\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"><path d=\"M4.5 6 L8 2.5 L11.5 6 M4.5 10 L8 13.5 L11.5 10\"/></svg>"},
    {"out", "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\" viewBox=\"0 0 16 16\" fill=\"none\" stroke=\"#000\" stroke-width=\"1.5\" stroke-linecap=\"round\" stroke-linejoin=\"round\"><path d=\"M4.75 11.25L11.25 4.75M5.75 4.75H11.25V10.25\"/></svg>"},
    {"more", "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\" viewBox=\"0 0 16 16\" fill=\"#000\"><circle cx=\"3\" cy=\"8\" r=\"1.4\"/><circle cx=\"8\" cy=\"8\" r=\"1.4\"/><circle cx=\"13\" cy=\"8\" r=\"1.4\"/></svg>"},
    {"command", "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\" viewBox=\"0 0 16 16\" fill=\"none\" stroke=\"#000\" stroke-width=\"1.5\" stroke-linecap=\"round\" stroke-linejoin=\"round\"><path d=\"M6 6 V4.25 A1.75 1.75 0 1 0 4.25 6 H11.75 A1.75 1.75 0 1 0 10 4.25 V11.75 A1.75 1.75 0 1 0 11.75 10 H4.25 A1.75 1.75 0 1 0 6 11.75 Z\"/></svg>"},
    {"info", "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\" viewBox=\"0 0 16 16\" fill=\"none\" stroke=\"#000\" stroke-width=\"1.5\" stroke-linecap=\"round\"><circle cx=\"8\" cy=\"8\" r=\"6.25\"/><path d=\"M8 7.6 V11 M8 5.1 V5.11\"/></svg>"},
#include "icons.inc"
};

static NSImage *icon_named(NSString *name) {
    for (size_t i = 0; i < sizeof k_icons / sizeof *k_icons; i++) {
        if (![name isEqualToString:@(k_icons[i].name)]) continue;
        return [[NSImage alloc] initWithData:[NSData dataWithBytes:k_icons[i].svg length:strlen(k_icons[i].svg)]];
    }
    return nil;
}

// The coverage of icon `name` at `pt` points in a side x side box, one byte per pixel. Of sixteen
// sub-pixel positions around the centre it keeps the one with the crispest edges.
static NSData *icon_coverage(NSString *name, double pt, double scale, size_t side) {
    NSImage *image = icon_named(name);
    if (!image) return nil;
    NSSize size = NSMakeSize(round(pt * scale), round(pt * scale));
    image.size = size;
    NSMutableData *best = nil;
    double best_score = -1.0;
    for (int step = 0; step < 16; step++) {
        NSMutableData *px = [NSMutableData dataWithLength:side * side * 4];
        CGContextRef c = bitmap(px.mutableBytes, side);
        if (!c) return nil;
        double x = floor((side - size.width) / 2.0) + (step % 4) * 0.25, y = floor((side - size.height) / 2.0) + (step / 4) * 0.25;
        draw_image(c, image, NSMakeRect(x, y, size.width, size.height));
        CGContextRelease(c);
        const uint8_t *p = px.bytes;
        double score = 0.0;
        for (size_t i = 0; i < side * side; i++) score += (double)p[i * 4 + 3] * p[i * 4 + 3];
        if (score > best_score) { best_score = score; best = px; }
    }
    NSMutableData *out = [NSMutableData dataWithLength:side * side];
    const uint8_t *p = best.bytes;
    uint8_t *q = out.mutableBytes;
    for (size_t i = 0; i < side * side; i++) q[i] = p[i * 4 + 3];
    return out;
}

// Menus. Blood builds a menu bar (app, Edit, View, Window) with its first window and keeps pointers into the
// Edit and Window menus, so rows are added to that bar and it is never replaced.
#define ROW_REMOVED 8

@interface BloodcastMenus : NSObject
@end

static BloodcastMenus *g_menus;
static NSMenu *g_icon_menu;
static NSStatusItem *g_icon;
static NSString *g_icon_rows;
static uint64_t g_choice;

// Ends the loop's wait for something that reaches the app without an event Blood knows.
static void wake_loop(void) {
    NSEvent *wake = [NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSZeroPoint modifierFlags:0 timestamp:0
                                   windowNumber:0 context:nil subtype:0 data1:0 data2:0];
    [NSApp postEvent:wake atStart:NO];
}

// Keeps the choice for the loop: a row pressed by VoiceOver, or the icon dragged away.
static void choose(uint64_t row) {
    g_choice = row;
    wake_loop();
}

static NSString *g_latest;

// Asks `url`, GitHub's record of the latest release, for its version number. Nothing is kept: no cookies, no
// cache, no login. The answer comes through `bloodcast_latest`.
void bloodcast_ask_latest(const uint8_t *url, size_t len) {
    static NSURLSession *session;
    if (!session) {
        NSURLSessionConfiguration *how = NSURLSessionConfiguration.ephemeralSessionConfiguration;
        how.timeoutIntervalForRequest = 15;
        how.timeoutIntervalForResource = 30;
        how.HTTPShouldSetCookies = NO;
        how.URLCache = nil;
        how.HTTPAdditionalHeaders = @{@"Accept": @"application/vnd.github+json", @"User-Agent": @"Bloodcast"};
        session = [NSURLSession sessionWithConfiguration:how];
    }
    g_latest = nil;
    [[session dataTaskWithURL:[NSURL URLWithString:text_of(url, len)] completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
        NSString *tag = @"";
        BOOL ok = !error && [response isKindOfClass:NSHTTPURLResponse.class] && ((NSHTTPURLResponse *)response).statusCode == 200;
        id told = ok && data ? [NSJSONSerialization JSONObjectWithData:data options:0 error:nil] : nil;
        id name = [told isKindOfClass:NSDictionary.class] ? told[@"tag_name"] : nil;
        if ([name isKindOfClass:NSString.class] && [name length] <= 24) tag = name;
        dispatch_async(dispatch_get_main_queue(), ^{
            g_latest = tag;
            wake_loop();
        });
    }] resume];
}

// Writes the version GitHub told, once. Returns its length, 0 when there was no usable answer, or -1 while
// there is none yet.
int64_t bloodcast_latest(uint8_t *out, size_t cap) {
    NSString *tag = g_latest;
    if (!tag) return -1;
    g_latest = nil;
    return (int64_t)put_text(tag, out, cap);
}

static int64_t g_right = -1;

// Where the palette was right-clicked since the last call, as x * 65536 + y in whole points from its top left,
// or -1. Blood has no message for the right button, so the first call begins to listen for it.
int64_t bloodcast_right_click(void) {
    static id monitor;
    if (!monitor) {
        monitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskRightMouseDown | NSEventMaskLeftMouseDown handler:^NSEvent *(NSEvent *e) {
            BOOL right = e.type == NSEventTypeRightMouseDown || (e.modifierFlags & NSEventModifierFlagControl);
            NSView *metal = right && e.window && e.window == palette_window() ? metal_view_in(e.window.contentView) : nil;
            if (!metal) return e;
            NSPoint p = [metal convertPoint:e.locationInWindow fromView:nil];
            if (!NSPointInRect(p, metal.bounds)) return e;
            g_right = (int64_t)p.x * 65536 + (int64_t)p.y;
            wake_loop();
            return e;
        }];
    }
    int64_t at = g_right;
    g_right = -1;
    return at;
}

// Presses and releases the right button, or the left one with Control, at a point of the palette, for the
// self-check.
void bloodcast_right_press(float x, float y, uint64_t control) {
    NSWindow *w = palette_window();
    NSView *metal = metal_view_in(w.contentView);
    if (!metal) return;
    NSPoint at = [metal convertPoint:NSMakePoint(x, y) toView:nil];
    NSEventType types[] = { control ? NSEventTypeLeftMouseDown : NSEventTypeRightMouseDown, control ? NSEventTypeLeftMouseUp : NSEventTypeRightMouseUp };
    NSEvent *down = [NSEvent mouseEventWithType:types[0] location:at modifierFlags:control ? NSEventModifierFlagControl : 0 timestamp:NSProcessInfo.processInfo.systemUptime
                                   windowNumber:w.windowNumber context:nil eventNumber:0 clickCount:1 pressure:1];
    NSEvent *up = [NSEvent mouseEventWithType:types[1] location:at modifierFlags:down.modifierFlags timestamp:down.timestamp + 0.08
                                 windowNumber:w.windowNumber context:nil eventNumber:0 clickCount:1 pressure:0];
    [NSApp postEvent:down atStart:NO];
    // A finger takes about this long.
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 80 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ [NSApp postEvent:up atStart:NO]; });
}

@implementation BloodcastMenus
- (void)choose:(NSMenuItem *)row { choose((uint64_t)row.tag); }
- (void)observeValueForKeyPath:(NSString *)path ofObject:(id)object change:(NSDictionary *)change context:(void *)context {
    (void)path; (void)change; (void)context;
    // Our own switch changes it too, but then the setting is off already.
    if (object == g_icon && !g_icon.visible) choose(ROW_REMOVED);
}
@end

// Adds rows to `menu`, from `at` on: lines of number, key, modifiers and words, or empty for a separator.
static void add_rows(NSMenu *menu, NSInteger at, NSString *rows) {
    NSArray<NSString *> *lines = [rows componentsSeparatedByString:@"\n"];
    for (NSUInteger i = 0; i + 1 < lines.count; i++) {
        NSArray<NSString *> *p = [lines[i] componentsSeparatedByString:@"\t"];
        NSMenuItem *row = NSMenuItem.separatorItem;
        if (p.count == 4) {
            unichar key = (unichar)p[1].integerValue;
            NSInteger mods = p[2].integerValue;
            row = [[NSMenuItem alloc] initWithTitle:p[3] action:@selector(choose:) keyEquivalent:key ? [NSString stringWithCharacters:&key length:1] : @""];
            row.keyEquivalentModifierMask = (mods & 1 ? NSEventModifierFlagCommand : 0) | (mods & 2 ? NSEventModifierFlagShift : 0)
                                          | (mods & 4 ? NSEventModifierFlagOption : 0) | (mods & 8 ? NSEventModifierFlagControl : 0);
            row.target = g_menus;
            row.tag = p[0].integerValue;
        }
        [menu insertItem:row atIndex:at++];
    }
}

// Puts Bloodcast's rows into the app menu, a Help menu and the menu behind the icon. The first two are made
// once. Returns 0 while there is no menu bar yet.
uint64_t bloodcast_set_menus(const uint8_t *app, size_t app_len, const uint8_t *help, size_t help_len, const uint8_t *icon, size_t icon_len) {
    NSMenu *bar = NSApp.mainMenu;
    if (!bar.numberOfItems) return 0;
    if (!g_menus) {
        g_menus = [BloodcastMenus new];
        g_icon_menu = [[NSMenu alloc] initWithTitle:@"Bloodcast"];
        add_rows(bar.itemArray[0].submenu, 0, text_of(app, app_len));
        // The View menu holds only Enter Full Screen, which no window here can do.
        for (NSMenuItem *top in bar.itemArray) {
            if ([top.submenu indexOfItemWithTarget:nil andAction:@selector(toggleFullScreen:)] >= 0) { [bar removeItem:top]; break; }
        }
        NSMenuItem *top = [bar addItemWithTitle:@"Help" action:nil keyEquivalent:@""];
        top.submenu = [[NSMenu alloc] initWithTitle:@"Help"];
        add_rows(top.submenu, 0, text_of(help, help_len));
        NSApp.helpMenu = top.submenu;
    }
    NSString *rows = text_of(icon, icon_len);
    if (![rows isEqualToString:g_icon_rows]) {
        g_icon_rows = rows;
        [g_icon_menu removeAllItems];
        add_rows(g_icon_menu, 0, rows);
    }
    return 1;
}

// Shows (1) or hides (0) the icon in the menu bar, or dims it (2). Returns whether it is there, as far as macOS tells: it says
// nothing when the user has not allowed it in System Settings, Menu Bar.
uint64_t bloodcast_menu_icon(uint64_t show) {
    if (show && !g_icon && g_menus) {
        g_icon = [NSStatusBar.systemStatusBar statusItemWithLength:NSSquareStatusItemLength];
        g_icon.autosaveName = @"Bloodcast";
        // Bloodcast works without it, so Cmd-dragging it away is fine.
        g_icon.behavior = NSStatusItemBehaviorRemovalAllowed;
        NSImage *mark = icon_named(@"bloodcast");
        mark.template = YES;
        mark.accessibilityDescription = @"Bloodcast";
        g_icon.button.image = mark;
        g_icon.menu = g_icon_menu;
        g_icon.visible = YES;
        [g_icon addObserver:g_menus forKeyPath:@"visible" options:0 context:NULL];
    }
    if (g_icon && g_icon.visible != (show != 0)) g_icon.visible = show != 0;
    g_icon.button.appearsDisabled = show == 2;
    return g_icon.visible;
}

// Shows `rows` as a menu over the button at (x, y) in the settings window, with row `on` ticked, and waits
// until it closes. The choice arrives in bloodcast_menu_choice.
uint64_t bloodcast_pop_up(const uint8_t *rows, size_t len, uint64_t on, float x, float y) {
    NSView *view = settings_window().contentView;
    if (!view || !g_menus) return 0;
    NSMenu *menu = [[NSMenu alloc] initWithTitle:@""];
    add_rows(menu, 0, text_of(rows, len));
    NSMenuItem *ticked = [menu itemWithTag:(NSInteger)on];
    ticked.state = NSControlStateValueOn;
    CGFloat top = view.isFlipped ? y : view.bounds.size.height - y;
    return [menu popUpMenuPositioningItem:ticked atLocation:NSMakePoint(x - 11, top) inView:view];
}

// The accent colour from System Settings as 0xRRGGBB, as it looks on dark ground.
uint32_t bloodcast_accent(void) {
    __block uint32_t rgb = 0x0A84FF;
    [[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua] performAsCurrentDrawingAppearance:^{
        NSColor *c = [NSColor.controlAccentColor colorUsingColorSpace:NSColorSpace.sRGBColorSpace];
        if (c) rgb = (uint32_t)lround(c.redComponent * 255) << 16 | (uint32_t)lround(c.greenComponent * 255) << 8 | (uint32_t)lround(c.blueComponent * 255);
    }];
    return rgb;
}

// The number of the row chosen last, once, or 0.
uint64_t bloodcast_menu_choice(void) {
    uint64_t row = g_choice;
    g_choice = 0;
    return row;
}

static NSInteger row_in(NSMenu *menu, uint64_t row) { return menu ? [menu indexOfItemWithTag:(NSInteger)row] : -1; }

// Chooses a row as a click would, for the self-check.
uint64_t bloodcast_menu_press(uint64_t row) {
    NSMenu *menu = row_in(g_icon_menu, row) >= 0 ? g_icon_menu : NSApp.mainMenu.itemArray.firstObject.submenu;
    NSInteger at = row_in(menu, row);
    if (at < 0) return 0;
    [menu performActionForItemAtIndex:at];
    return 1;
}

// For the self-check: 1 the icon is on, 2 the app menu has its rows, 4 Bloodcast has a Dock icon, 8 the
// menu bar on screen is Bloodcast's.
uint64_t bloodcast_menu_state(void) {
    return (g_icon.visible ? 1 : 0) | (row_in(NSApp.mainMenu.itemArray.firstObject.submenu, 4) >= 0 ? 2 : 0)
         | (NSApp.activationPolicy == NSApplicationActivationPolicyRegular ? 4 : 0)
         | (NSWorkspace.sharedWorkspace.menuBarOwningApplication.processIdentifier == getpid() ? 8 : 0);
}

// The scale of the display the palette, or the settings window, is on.
float bloodcast_scale(uint64_t settings) {
    CGFloat s = (settings ? settings_window() : palette_window()).backingScaleFactor;
    if (s <= 0.0) s = NSScreen.mainScreen.backingScaleFactor;
    return s > 0.0 ? (float)s : 1.0f;
}

// Draws one icon as straight-alpha sRGB RGBA in a square of `box` points at `scale`, and returns its
// side in pixels, or 0 when `name` has no icon.
//   kind 0: the icon of the app or file at path `name`, or of Bloodcast itself when `name` is empty
//   kind 1: icon `name` in colour `ink`
uint64_t bloodcast_draw_icon(uint64_t kind, float box, float pt, float scale, uint32_t ink,
                             const uint8_t *name, size_t name_len, uint8_t *out, size_t cap) {
    @autoreleasepool {
        size_t side = (size_t)lroundf(box * scale);
        if (side == 0 || side * side * 4 > cap) return 0;
        memset(out, 0, side * side * 4);
        NSString *n = [[NSString alloc] initWithBytes:name length:name_len encoding:NSUTF8StringEncoding];
        if (!n) return 0;
        if (kind == 1) {
            NSData *mask = icon_coverage(n, pt, scale, side);
            if (!mask) return 0;
            const uint8_t *m = mask.bytes;
            // Blood blends in linear light, where a half-covered pixel comes out too bright on a dark
            // panel. Bend the coverage so it lands where ordinary blending would put it.
            double light = (0.2126 * ((ink >> 16) & 255) + 0.7152 * ((ink >> 8) & 255) + 0.0722 * (ink & 255)) / 255.0;
            double back = 0.2, lb = to_linear(back), span = to_linear(light) - lb;
            for (size_t i = 0; i < side * side; i++) {
                double a = m[i] / 255.0;
                if (span > 0.02) a = (to_linear(back + a * (light - back)) - lb) / span;
                out[i * 4] = (ink >> 16) & 255; out[i * 4 + 1] = (ink >> 8) & 255; out[i * 4 + 2] = ink & 255;
                out[i * 4 + 3] = (uint8_t)lround(a * 255.0);
            }
            return side;
        }
        CGContextRef c = bitmap(out, side);
        if (!c) return 0;
        NSString *path = n.length ? n.stringByResolvingSymlinksInPath : NSBundle.mainBundle.bundlePath;
        // Another macOS can keep a pane's icon elsewhere. The app it opens in will do.
        if ([path.pathExtension isEqualToString:@"appex"] && ![NSFileManager.defaultManager fileExistsAtPath:path]) path = @"/System/Applications/System Settings.app";
        draw_image(c, [NSWorkspace.sharedWorkspace iconForFile:path], NSMakeRect(0, 0, side, side));
        CGContextRelease(c);
        for (size_t i = 0; i < side * side; i++) {
            uint8_t *p = out + i * 4;
            if (p[3] > 0 && p[3] < 255) for (int k = 0; k < 3; k++) p[k] = (uint8_t)MIN(255, (p[k] * 255 + p[3] / 2) / p[3]);
        }
        return side;
    }
}

// Saves the palette or the settings window as macOS shows it, glass included, for the self-check. An app
// may always look at its own windows. Returns 0 when that is not possible.
uint64_t bloodcast_photograph(uint64_t settings, const uint8_t *path, size_t len) {
    @autoreleasepool {
        NSWindow *w = settings ? settings_window() : palette_window();
        CGImageRef (*take)(CGRect, uint32_t, uint32_t, uint32_t) =
            (CGImageRef (*)(CGRect, uint32_t, uint32_t, uint32_t))dlsym(RTLD_DEFAULT, "CGWindowListCreateImage");
        if (!w.visible || !take) return 0;
        CGImageRef image = take(CGRectNull, 1 << 3, (uint32_t)w.windowNumber, 1);
        if (!image) return 0;
        NSData *png = [[[NSBitmapImageRep alloc] initWithCGImage:image] representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
        CGImageRelease(image);
        return [png writeToFile:text_of(path, len) atomically:YES] ? 1 : 0;
    }
}

#include "plugin_platform.h"
#include "windows.inc"
#include "selection.inc"
#include "plugin_secret.inc"

void bc_wake(void) { wake_loop(); }
pid_t bc_source_pid(void) { return g_target; }
pid_t bc_front_pid(void) { return NSWorkspace.sharedWorkspace.frontmostApplication.processIdentifier; }
BOOL bc_selection_allowed(void) { return bloodcast_can_paste() != 0; }
NSInteger bc_board_stamp(void) { return NSPasteboard.generalPasteboard.changeCount; }
BOOL bc_store_secret(NSInteger stamp, NSString *value, int seconds) {
    return bc_copy_secret(NSPasteboard.generalPasteboard,stamp,value,seconds);
}
NSString *bc_icon_path(NSString *bundle) {
    return [NSWorkspace.sharedWorkspace URLForApplicationWithBundleIdentifier:bundle].path;
}

NSString *bc_running(NSString *bundle, NSArray *visible) {
    if (!visible.count) return nil;
    for (NSRunningApplication *app in [NSRunningApplication runningApplicationsWithBundleIdentifier:bundle]) {
        NSString *file = app.bundleURL.path;
        if (!app.terminated && file && [visible containsObject:file]) return file;
    }
    return nil;
}
