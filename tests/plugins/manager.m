#import "../../native/plugin_runtime.m"
#import "../../native/mac/bloodcast_mac.m"
#import <objc/runtime.h>

static uint8_t bytes[65536];
static NSArray<NSWindow *> *windows;

static NSString *exchange(NSString *value, BOOL load) {
    NSData *input = [value dataUsingEncoding:NSUTF8StringEncoding];
    size_t len = (load ? bloodcast_plugins_load : bloodcast_plugins_poll)(input.bytes,input.length,bytes,sizeof(bytes));
    assert([windows isEqual:NSApp.windows]);
    return text_of(bytes,len);
}

static NSString *event(NSString *visible) {
    for (int i = 0; i < 400; i++) {
        NSString *s = exchange(visible,NO);
        if (s.length) return s;
        [NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    }
    return @"timeout";
}

static void expect(NSString *got, NSString *want) {
    if (![got isEqual:want]) {
        fprintf(stderr,"Expected <%s>, got <%s>\n",want.UTF8String,got.UTF8String);
        exit(1);
    }
}

static int invoke(NSString *key) {
    NSData *input = [key dataUsingEncoding:NSUTF8StringEncoding];
    int outcome = (int)bloodcast_plugins_invoke(input.bytes,input.length);
    assert([windows isEqual:NSApp.windows]);
    return outcome;
}

static NSString *query(NSString *text) {
    NSData *input = [text dataUsingEncoding:NSUTF8StringEncoding];
    size_t n = bloodcast_plugins_query(input.bytes,input.length,bytes,sizeof(bytes));
    assert([windows isEqual:NSApp.windows]);
    return n == 1 ? @"pending" : text_of(bytes,n);
}

static NSString *answer(NSString *text) {
    for (int i = 0; i < 400; i++) {
        NSString *s = query(text);
        if (![s isEqual:@"pending"]) return s;
        [NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        exchange(@"",NO);
    }
    return @"timeout";
}

static NSString *preferences(void) {
    size_t n = bloodcast_preferences_load(bytes,sizeof(bytes));
    return text_of(bytes,n);
}

static uint64_t savePreferences(NSString *text) {
    NSData *input = [text dataUsingEncoding:NSUTF8StringEncoding];
    return bloodcast_preferences_save(input.bytes,input.length);
}

static void checkPreferences(NSString *home) {
    // #given
    NSString *file = [home stringByAppendingPathComponent:@".bloodcast/plugin-data/sample/settings.json"];
    NSString *defaults = @"sample\tmessage\ttext\tLabel\t\t\t\t\t\n"
        @"sample\tstepSize\tnumber\tStep\t1\t-5\t10\t\t1\n"
        @"sample\tnotify\tboolean\tNotifications\ttrue\t\t\t\ttrue\n"
        @"sample\ttone\tselect\tTone\tBell\t\t\tBell|Tap\tBell\n"
        @"sample\ttargets\tmultiselect\tTargets\t\t\t\tDock|Menu bar\t\n"
        @"@suggest\tplugin:sample:fire\tfire\tcmd+shift+f\n";
    expect(preferences(),defaults);
    assert(![NSFileManager.defaultManager fileExistsAtPath:file]);

    // #when
    NSString *change = @"sample\nmessage\tHello | world\nstepSize\t-2\nnotify\tfalse\ntone\tTap\ntargets\tMenu bar|Dock";
    assert(savePreferences(change) == 1);

    // #then
    NSData *saved = [NSData dataWithContentsOfFile:file];
    NSDictionary *expected = @{@"message":@"Hello | world", @"stepSize":@(-2), @"notify":@NO,
                               @"tone":@"Tap", @"targets":@[@"Menu bar", @"Dock"]};
    assert([expected isEqual:[NSJSONSerialization JSONObjectWithData:saved options:0 error:nil]]);
    expect(preferences(),@"sample\tmessage\ttext\tLabel\tHello | world\t\t\t\t\n"
        @"sample\tstepSize\tnumber\tStep\t-2\t-5\t10\t\t1\n"
        @"sample\tnotify\tboolean\tNotifications\tfalse\t\t\t\ttrue\n"
        @"sample\ttone\tselect\tTone\tTap\t\t\tBell|Tap\tBell\n"
        @"sample\ttargets\tmultiselect\tTargets\tMenu bar|Dock\t\t\tDock|Menu bar\t\n"
        @"@suggest\tplugin:sample:fire\tfire\tcmd+shift+f\n");
    for (NSString *invalid in @[@"sample\nnotify\tfalse", [change stringByAppendingString:@"\nnotify\ttrue"],
          [change stringByReplacingOccurrencesOfString:@"-2" withString:@"11"],
          [change stringByReplacingOccurrencesOfString:@"Tap" withString:@"Not available"],
          [change stringByReplacingOccurrencesOfString:@"Menu bar|Dock" withString:@"Dock|Dock"]]) {
        assert(savePreferences(invalid) == 0);
        assert([saved isEqual:[NSData dataWithContentsOfFile:file]]);
    }

    // #given
    assert([@"{\"other\":7,\"notify\":false}" writeToFile:file atomically:YES encoding:NSUTF8StringEncoding error:nil]);
    // #when
    assert(savePreferences(@"sample") == 0);
    expect(preferences(),[defaults stringByReplacingOccurrencesOfString:@"Notifications\ttrue" withString:@"Notifications\tfalse"]);
    assert(savePreferences(@"sample") == 1);
    // #then
    NSData *reset = [NSData dataWithContentsOfFile:file];
    assert([@{@"other":@7} isEqual:[NSJSONSerialization JSONObjectWithData:reset options:0 error:nil]]);
    expect(preferences(),defaults);

    // #given
    assert([@"{" writeToFile:file atomically:YES encoding:NSUTF8StringEncoding error:nil]);
    // #when
    expect(preferences(),@"!Check sample/settings.json and reload with Cmd+R.\n@suggest\tplugin:sample:fire\tfire\tcmd+shift+f\n");
    assert(savePreferences(change) == 0);
    // #then
    expect([NSString stringWithContentsOfFile:file encoding:NSUTF8StringEncoding error:nil],@"{");
    assert([NSFileManager.defaultManager removeItemAtPath:file error:nil]);

    // #given
    NSString *other = [home stringByAppendingPathComponent:@"other.json"];
    assert([@"{}" writeToFile:other atomically:YES encoding:NSUTF8StringEncoding error:nil]);
    assert([NSFileManager.defaultManager createSymbolicLinkAtPath:file withDestinationPath:other error:nil]);
    // #when
    expect(preferences(),@"!Check sample/settings.json and reload with Cmd+R.\n@suggest\tplugin:sample:fire\tfire\tcmd+shift+f\n");
    assert(savePreferences(change) == 0);
    // #then
    expect([NSFileManager.defaultManager destinationOfSymbolicLinkAtPath:file error:nil],other);
    expect([NSString stringWithContentsOfFile:other encoding:NSUTF8StringEncoding error:nil],@"{}");
    assert([NSFileManager.defaultManager removeItemAtPath:file error:nil]);
}

static void checkQueries(NSString *home) {
    NSString *log = [home stringByAppendingPathComponent:@".bloodcast/plugin-data/quotes/requests"];
    for (NSString *invalid in @[@"Spotify", @"20 kg in lb", @"5 xyz in eur", @"1 usd in eu and more"])
        expect(query(invalid),@"");
    expect(query(@"999 uah"),@"pending");
    expect(query(@""),@"");
    expect(answer(@"200 uah"),@"results\n200 UAH\t200\t\n");
    expect(query(@"200 uah"),@"");
    expect(answer(@"200 UAH in "),@"results\n200 UAH in\t200\t\n");
    expect(answer(@"200 uah IN e"),@"results\n200 UAH in E\t200\t\n");
    expect(answer(@" 20,5  eur To usd "),@"results\n20.5 EUR to USD\t20.5\t\n");
    expect(answer(@"42 usd"),@"error\tInvalid plugin response\n");
    expect(answer(@"43 usd"),@"error\tInvalid plugin response\n");

    // Change the query only after the old child has actually started.
    NSString *old = @"44 uah in eur";
    for (int i = 0; i < 300; i++) {
        expect(query(old),@"pending");
        NSString *seen = [NSString stringWithContentsOfFile:log encoding:NSUTF8StringEncoding error:nil];
        if ([seen hasSuffix:@"44 UAH in EUR\n"]) break;
        [NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    }
    expect(query(@"2 eur"),@"pending");
    expect(answer(old),@"results\n44 UAH in EUR\t44\t\n");
    expect([NSString stringWithContentsOfFile:log encoding:NSUTF8StringEncoding error:nil],
           @"200 UAH\n200 UAH in\n200 UAH in E\n20.5 EUR to USD\n42 USD\n43 USD\n44 UAH in EUR\n44 UAH in EUR\n");
    expect(query(@"123 usd"),@"pending");
    expect(exchange(home,YES),@"@queries\n");
    expect(query(@""),@"");
    bloodcast_plugins_stop();
}

static void expectSilentCompletion(void) {
    for (int i = 0; i < 400 && bc_active; i++) {
        expect(exchange(@"",NO),@"");
        [NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    }
    assert(!bc_active);
    expect(exchange(@"",NO),@"");
}

static void checkPassword(NSString *catalog) {
    // #given
    NSPasteboard *board = [NSPasteboard pasteboardWithUniqueName];
    assert(board && ![board.name isEqual:NSPasteboardNameGeneral]);
    Method general = class_getClassMethod(NSPasteboard.class,@selector(generalPasteboard));
    IMP previous = method_setImplementation(general,imp_implementationWithBlock(^NSPasteboard *(id obj) { return board; }));
    assert(NSPasteboard.generalPasteboard == board);
    assert([catalog containsString:@"@number\tplugin:password:generate\n"]);
    assert(savePreferences(@"password\nlength\t16\nclasses\tUppercase|Lowercase|Digits|Symbols\nclearSeconds\t5") == 0);
    assert([preferences() containsString:@"@suggest\tplugin:password:generate\tpw\t\n"]);
    assert(savePreferences(@"password\nlength\t16\nclasses\tUppercase|Lowercase|Digits|Symbols\nclearSeconds\t5") == 1);

    // #when
    assert(invoke(@"plugin:password:generate\t24") == 2);
    expectSilentCompletion();

    // #then
    assert(bloodcast_clipboard_stamp() < 0);
    assert([board stringForType:NSPasteboardTypeString].length == 24);
    NSInteger first = board.changeCount;
    [board clearContents];
    [board setString:@"later" forType:NSPasteboardTypeString];
    bc_clear_secret(first);
    expect([board stringForType:NSPasteboardTypeString],@"later");

    // #given
    assert(invoke(@"plugin:password:generate") == 2);
    expectSilentCompletion();
    assert([board stringForType:NSPasteboardTypeString].length == 16);
    // #when
    [NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:5.5]];
    // #then
    assert(![board stringForType:NSPasteboardTypeString]);
    assert(invoke(@"plugin:password:generate\tbad") == 7);
    method_setImplementation(general,previous);
    [board releaseGlobally];
}

static void writingFixture(NSString *dir, NSDictionary *fixture) {
    NSData *data = [NSJSONSerialization dataWithJSONObject:fixture options:0 error:nil];
    assert([data writeToFile:[dir stringByAppendingPathComponent:@"fixture.json"] atomically:YES]);
}

static void checkWritingErrors(NSString *dir) {
    // #given
    writingFixture(dir,@{@"reply":@{@"kind":@"error",@"message":@"Not connected"}});
    g_target = bc_front_pid();
    assert(invoke(@"plugin:writing:english") == 2);
    expect(event(@""),@"working\t");
    expect(event(@""),@"failed\tNot connected");
    bloodcast_transform_clear();

    // #when
    writingFixture(dir,@{@"reply":@{@"kind":@"error",@"message":@"Not connected",@"text":@"Unexpected"}});
    g_target = bc_front_pid();
    assert(invoke(@"plugin:writing:english") == 2);
    expect(event(@""),@"working\t");
    // #then
    expect(event(@""),@"failed\tInvalid plugin response");
    bloodcast_transform_clear();
}

static void checkWritingRestart(NSString *dir, BCSelection *sample) {
    // #given
    NSString *pidFile = [dir stringByAppendingPathComponent:@"pid"];
    assert([NSFileManager.defaultManager removeItemAtPath:pidFile error:nil]);
    writingFixture(dir,@{@"delay":@6});
    sample.text = @"obsolete";
    g_target = bc_front_pid();
    assert(invoke(@"plugin:writing:english") == 2);
    expect(event(@""),@"working\t");
    pid_t pid = 0;
    for (int i = 0; i < 300 && !pid; i++) {
        [NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        pid = [NSString stringWithContentsOfFile:pidFile encoding:NSUTF8StringEncoding error:nil].intValue;
    }
    assert(pid > 0 && kill(pid,0) == 0);
    writingFixture(dir,@{});
    sample.text = @"current";

    // #when
    bloodcast_transform_clear();
    g_target = bc_front_pid();
    assert(invoke(@"plugin:writing:english") == 2);

    // #then
    expect(event(@""),@"working\t");
    expect(event(@""),@"result\tCURRENT");
    assert(kill(pid,0) == -1 && errno == ESRCH);
    bloodcast_transform_clear();
}

static void checkBackgroundFailure(NSString *home, NSString *script, NSString *finder, NSString *catalog) {
    // #given
    NSString *original = [NSString stringWithContentsOfFile:script encoding:NSUTF8StringEncoding error:nil];
    assert(original.length);
    assert([@"exit 1" writeToFile:script atomically:YES encoding:NSUTF8StringEncoding error:nil]);
    // #when
    NSString *notice = event(finder);
    // #then
    expect(notice,@"background\tPlugin changed or disabled. Reload with Cmd+R.\n");
    assert(invoke(@"plugin:sample:fire") == 6);
    assert([original writeToFile:script atomically:YES encoding:NSUTF8StringEncoding error:nil]);
    expect(exchange(home,YES),catalog);
}

static int checkMode(int argc, char **argv) {
    @autoreleasepool {
        assert(argc == 3);
        NSString *home = @(argv[1]), *mode = @(argv[2]);
        NSString *catalog = exchange(home,YES);
        if ([mode isEqual:@"selection"] || [mode isEqual:@"writing"]) {
            NSString *dir = [home stringByAppendingPathComponent:@".bloodcast/plugin-data/writing"];
            assert([NSFileManager.defaultManager createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil]);
            writingFixture(dir,@{});
            BCSelection *sample = [BCSelection new];
            sample.text = @"Hello\nworld";
            Method reader = class_getInstanceMethod(BCTransformSession.class,@selector(readSelection));
            method_setImplementation(reader,imp_implementationWithBlock(^id(id session) { return sample; }));
            Method allowed = class_getClassMethod(BCTransformSession.class,@selector(allowed));
            method_setImplementation(allowed,imp_implementationWithBlock(^BOOL(id obj) { return NO; }));
            assert(invoke(@"plugin:writing:english") == 3);
            assert(!bc_transform && !bc_active && [windows isEqual:NSApp.windows]);
            method_setImplementation(allowed,imp_implementationWithBlock(^BOOL(id obj) { return YES; }));
            g_target = bc_front_pid();
            assert(invoke(@"plugin:writing:english") == 2);
            assert(invoke(@"plugin:writing:english") == 5);
            if ([mode isEqual:@"writing"]) {
                expect(event(@""),@"review\tHello\nworld");
                assert(!bc_active);
                bloodcast_transform_send();
            }
            expect(event(@""),@"working\t");
            expect(event(@""),@"result\tHELLO\nWORLD");
            assert([windows isEqual:NSApp.windows]);
            bloodcast_transform_clear();
            if ([mode isEqual:@"selection"]) {
                checkWritingErrors(dir);
                checkWritingRestart(dir,sample);
            }
            sample.text = @"   ";
            g_target = bc_front_pid();
            assert(invoke(@"plugin:writing:english") == 2);
            expect(event(@""),@"failed\tNo readable selection. Select text first.");
            assert(!bc_active && [windows isEqual:NSApp.windows]);
            BCSelection *a = [BCSelection new], *b = [BCSelection new];
            a.pid = b.pid = 42;
            a.window = b.window = @"window";
            a.element = b.element = @"field";
            a.text = b.text = @"same";
            a.range = b.range = [NSValue valueWithRange:NSMakeRange(0,4)];
            assert(bc_same_selection(a,b));
            b.window = @"another";
            assert(!bc_same_selection(a,b));
            b.window = a.window;
            b.range = [NSValue valueWithRange:NSMakeRange(5,4)];
            assert(!bc_same_selection(a,b));
            bloodcast_plugins_stop();
            assert(!bc_transform);
            return 0;
        }
        if ([mode isEqual:@"password"]) {
            checkPassword(catalog);
            bloodcast_plugins_stop();
            return 0;
        }
        if ([mode isEqual:@"windows"]) {
            // #given
            NSString *key = @"plugin:windows:left-half";
            BCWindowRequest *request = [BCWindowRequest new];
            request.area = CGRectMake(-1440,24,1440,850);
            request.command = key;
            NSDictionary *frame = @{@"v":@1,@"id":@"5",@"kind":@"frame",@"anchor":@2,
                                    @"x":@720,@"y":@0,@"width":@720,@"height":@850};
            // #when
            NSMutableDictionary *outside = frame.mutableCopy;
            outside[@"x"] = @721;
            // #then
            assert(bc_reply(frame,@"5",BCInvoke,request));
            assert(!bc_reply(outside,@"5",BCInvoke,request));
            assert(!bc_reply(frame,@"5",BCInvoke,nil));
            assert(!bc_reply(frame,@"4",BCInvoke,request));
            assert([catalog containsString:@"plugin:windows:left-half\tLeft Half\t0\t@window\n"]);
            assert([preferences() containsString:@"@suggest\tplugin:windows:left-half\t\tctrl+shift+cmd+left\n"]);
            assert(invoke(key) == 4);
            // #given
            // The test process has no focused target. A valid reply must never move a different window.
            assert(g_target == 0);
            // #when
            bc_start(bc_commands[key],@"left-half",nil,nil,request,nil,nil,0);
            // #then
            expect(event(@""),@"error\tThe focused window changed\n");
            bloodcast_plugins_stop();
            return 0;
        }
        if ([mode isEqual:@"hints"] || [mode isEqual:@"shortcuts"]) {
            NSString *keys = @"@binding\tbinding.shortcut\n";
            expect(catalog,[mode isEqual:@"hints"] ? [@"@binding\tbinding.alias\n" stringByAppendingString:keys] : keys);
            assert(invoke(@"plugin:aliases:alias") == 0);
            assert(invoke(@"plugin:shortcuts:shortcut") == 0);
            expect(exchange(@"/System/Library/CoreServices/Finder.app",NO),@"");
            return 0;
        }
        if ([mode isEqual:@"queries"]) {
            expect(catalog,@"@queries\n");
            checkQueries(home);
            return 0;
        }
        NSString *fire = @"plugin:sample:fire";
        if ([mode isEqual:@"off"]) {
            expect(catalog,@"");
            assert(invoke(fire) == 0);
            expect(preferences(),@"");
            assert(savePreferences(@"sample") == 0);
            expect(query(@"200 uah in eur"),@"");
            return 0;
        }
        NSString *commands = @"plugin:sample:fire\tFire once\t1\t/System/Library/CoreServices/Finder.app\nplugin:sample:bad\tWrong request ID\t0\t/System/Library/CoreServices/Finder.app\nplugin:sample:report\tReport\t0\t/System/Library/CoreServices/Finder.app\n";
        NSString *finder = @"/System/Library/CoreServices/Finder.app";
        if ([mode isEqual:@"switches"]) {
            expect(catalog,commands);
            NSData *key = [fire dataUsingEncoding:NSUTF8StringEncoding];
            assert(!bc_switch(bc_root,@"plugin:sample:missing",NO));
            assert(!bc_switch(bc_root,@"plugin:sample:../fire",NO));
            assert(bloodcast_plugins_switch(key.bytes,key.length,0));
            assert(invoke(fire) == BCStartDisabled);
            expect(exchange(home,YES),[commands substringFromIndex:[commands rangeOfString:@"plugin:sample:bad"].location]);
            uint64_t count = bloodcast_plugins_inventory(bytes,sizeof(bytes));
            expect(text_of(bytes,count),@"package\tsample\tenabled\ncommand\tplugin:sample:fire\tFire once\t0\ncommand\tplugin:sample:bad\tWrong request ID\t1\ncommand\tplugin:sample:report\tReport\t1\n");
            assert(invoke(fire) == BCStartUnknown);
            assert(![preferences() containsString:@"@suggest\tplugin:sample:fire"]);
            assert(bloodcast_plugins_switch(key.bytes,key.length,1));
            expect(exchange(home,YES),commands);
            assert([preferences() containsString:@"@suggest\tplugin:sample:fire"]);
            return 0;
        }
        if ([mode isEqual:@"manual"]) {
            expect(catalog,commands);
            NSDictionary *invalid = @{@"protocol":@1, @"id":@"sample", @"run":@[@"/bin/true"],
                @"commands":@[@{@"id":@"run",@"title":@"Run",@"presentation":@"popup"}]};
            assert(!bc_manifest(invalid,@"sample"));
            checkPreferences(home);
            expect(exchange(finder,NO),@"");
            assert(invoke(fire) == 2);
            expectSilentCompletion();
            assert(invoke(@"plugin:sample:report") == 1);
            assert(invoke(fire) == 2);
            expect(event(finder),@"done\tSent\n");
            expectSilentCompletion();
            assert(invoke(@"plugin:sample:bad") == 2);
            expect(event(finder),@"error\tInvalid plugin response\n");
            return 0;
        }
        assert([mode isEqual:@"auto"]);
        expect(catalog,[commands stringByAppendingString:@"@decorators\n"]);
        expect(exchange(@"",NO),@"");
        expect(event(finder),@"status\tapp:/System/Library/CoreServices/Finder.app\ntext\t40\tReady\n");
        expect(exchange(@"",NO),@"status\tapp:/System/Library/CoreServices/Finder.app\n");
        // #given
        NSString *script = [home stringByAppendingPathComponent:@".bloodcast/plugins/sample/sample.rb"];
        checkBackgroundFailure(home,script,finder,catalog);
        preferences();
        assert(savePreferences(@"sample") == 1);
        // #when
        assert([@"exit 1" writeToFile:script atomically:YES encoding:NSUTF8StringEncoding error:nil]);
        // #then
        assert(savePreferences(@"sample") == 0);
        assert(invoke(fire) == 2);
        expect(event(@""),@"error\tPlugin changed or disabled. Reload with Cmd+R.\n");
        assert(invoke(fire) == 6);
        expect(exchange(home,YES),@"!Review changed or invalid plugin sample\n");
        assert(invoke(fire) == 0);
        bloodcast_plugins_stop();
    }
    return 0;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        alarm(18);
        // #given
        [NSApplication sharedApplication];
        windows = NSApp.windows.copy;
        // #when
        int result = checkMode(argc,argv);
        // #then
        assert([windows isEqual:NSApp.windows]);
        return result;
    }
}
