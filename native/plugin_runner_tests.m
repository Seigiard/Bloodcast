// clang -fobjc-arc -framework Foundation native/plugin_runner_tests.m -o /tmp/bc-runner && /tmp/bc-runner
#import "plugin_runner.inc"

static void check(NSString *name, NSString *script, NSData *input, NSData *expected,
                  NSString *expectedError, NSString *root, BOOL (^cancelled)(void)) {
    // #given
    NSString *data = [root stringByAppendingPathComponent:@"plugin data"];
    NSArray *args = @[@"/bin/sh", @"-c", script, @"plugin", @"$(exit 1)", root, data];
    __block BOOL done = NO;
    // #when
    bc_run_plugin(args, root, data, input, BCDecorate, cancelled, ^(NSData *output, NSString *error) {
        // #then
        dispatch_assert_queue(dispatch_get_main_queue());
        if (done || !(error == expectedError || [error isEqual:expectedError]) ||
            !(output == expected || [output isEqual:expected])) {
            fprintf(stderr, "FAIL %s (%s, %lu bytes)\n", name.UTF8String,
                    error.UTF8String ?: "success", (unsigned long)output.length);
            exit(1);
        }
        done = YES;
    });
    while (!done) [NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    printf("PASS %s\n", name.UTF8String);
}

static void checkStopped(NSString *marker) {
    pid_t pid = [NSString stringWithContentsOfFile:marker encoding:NSUTF8StringEncoding error:nil].intValue;
    // launchd reaps an orphaned grandchild asynchronously after the group receives SIGKILL.
    for (int i = 0; i < 50 && pid > 1 && kill(pid, 0) == 0; i++) usleep(10000);
    if (pid <= 1 || kill(pid, 0) != -1 || errno != ESRCH) {
        fprintf(stderr, "FAIL process %d did not stop\n", pid);
        exit(1);
    }
}

int main(void) {
    @autoreleasepool {
        alarm(9);
        setenv("BLOODCAST_TEST_SECRET", "private", 1);
        NSString *root = [NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
        NSData *request = [@"{}\n" dataUsingEncoding:NSUTF8StringEncoding];
        check(@"only stdout, fixed arguments, working directory and clean environment",
              @"test \"$1\" = '$(exit 1)' && test . -ef \"$2\" && test \"$BLOODCAST_PLUGIN_DATA\" = \"$3\" "
               "&& test -d \"$3\" && test -z \"$BLOODCAST_TEST_SECRET\" || exit 1; echo private >&2; cat",
              request, request, nil, root, nil);
        check(@"failure reports only the exit code", @"cat; echo private >&2; exit 37", request, nil,
              @"Plugin exited with code 37", root, nil);
        NSData *full = [NSMutableData dataWithLength:16384];
        check(@"request at limit", @"cat", full, full, nil, root, nil);
        check(@"request over limit", @"cat", [NSMutableData dataWithLength:16385], nil,
              @"Plugin request too large", root, nil);
        check(@"response at limit", @"cat >/dev/null; head -c 65536 /dev/zero", request,
              [NSMutableData dataWithLength:65536], nil, root, nil);
        check(@"response over limit", @"cat >/dev/null; head -c 65537 /dev/zero", request, nil,
              @"Plugin response too large", root, nil);
        check(@"unbounded stdout", @"cat; yes", request, nil, @"Plugin response too large", root, nil);
        NSString *leader = [root stringByAppendingPathComponent:@"leader"];
        check(@"cancel while running", @"trap '' TERM; echo $$ > leader; exec sleep 6",
              request, nil, @"Plugin cancelled", root, ^BOOL{
            return [NSFileManager.defaultManager fileExistsAtPath:leader];
        });
        checkStopped(leader);
        check(@"descendant holds stdout after leader exits", @"cat; (trap '' TERM; exec sleep 6) & echo $! > child; exit 0",
              request, nil, @"Plugin timed out", root, nil);
        checkStopped([root stringByAppendingPathComponent:@"child"]);
        [NSFileManager.defaultManager removeItemAtPath:root error:nil];
    }
}
