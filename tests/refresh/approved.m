#import "../../native/mac/bloodcast_mac.m"

// Report what the runner would execute without opening an app or launching a script.
int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc != 2) return 2;
        NSString *source = approved_refresh(@(argv[1]));
        if (!source) return 1;
        return fputs(source.UTF8String, stdout) < 0 ? 2 : 0;
    }
}
