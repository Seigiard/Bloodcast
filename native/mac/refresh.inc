#import <CommonCrypto/CommonDigest.h>

static NSString *refresh_hash(NSData *bytes) {
    unsigned char hash[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(bytes.bytes, (CC_LONG)bytes.length, hash);
    char hex[2 * CC_SHA256_DIGEST_LENGTH + 1];
    for (size_t i = 0; i < sizeof hash; ++i) snprintf(hex + 2*i, 3, "%02x", hash[i]);
    return [NSString stringWithUTF8String:hex];
}

// Both the grant and the script must be regular files. Never wait for a pipe on the UI thread.
static NSData *refresh_read(NSString *path, off_t limit) {
    int fd = open(path.fileSystemRepresentation, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW_ANY);
    if (fd < 0) return nil;
    struct stat st;
    NSMutableData *data = nil;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size <= limit) {
        data = [NSMutableData dataWithLength:(NSUInteger)st.st_size];
        if (read(fd, data.mutableBytes, data.length) != st.st_size) data = nil;
    }
    close(fd);
    return data;
}

static NSString *approved_refresh(NSString *script) {
    if (!script.isAbsolutePath) return nil;
    const char *home = getenv("HOME");
    char real[PATH_MAX];
    if (!home || home[0] != '/' || !realpath(home, real)) return nil;
    NSString *prefix = [@(home) stringByAppendingString:@"/.bloodcast/scripts/"];
    if (![script hasPrefix:prefix] || ![script hasSuffix:@".sh"]) return nil;
    NSString *relative = [script substringFromIndex:prefix.length];
    for (NSString *part in [relative componentsSeparatedByString:@"/"])
        if (!part.length || [part hasPrefix:@"."]) return nil;
    NSString *root = [@(real) stringByAppendingPathComponent:@".bloodcast"];
    NSString *key = refresh_hash([relative dataUsingEncoding:NSUTF8StringEncoding]);
    NSData *grant = refresh_read([root stringByAppendingFormat:@"/approved-refresh/%@", key], 64);
    if (grant.length != 64) return nil;
    NSData *bytes = refresh_read([root stringByAppendingFormat:@"/scripts/%@", relative], 65536);
    if (!bytes || memchr(bytes.bytes, 0, bytes.length) ||
        ![grant isEqualToData:[refresh_hash(bytes) dataUsingEncoding:NSASCIIStringEncoding]]) return nil;
    return [[NSString alloc] initWithData:bytes encoding:NSUTF8StringEncoding];
}

uint64_t bloodcast_refresh_target(const uint8_t *file, size_t n, const uint8_t *bundle, size_t bn, uint8_t *out, size_t cap) {
    @autoreleasepool {
        if (!n || !bn || memchr(file, 0, n) || memchr(bundle, 0, bn)) return 0;
        NSString *identifier = bloodcast_text_of(bundle, bn);
        if (!identifier.length || !approved_refresh(bloodcast_text_of(file, n))) return 0;
        NSURL *url = [NSWorkspace.sharedWorkspace URLForApplicationWithBundleIdentifier:identifier];
        return url ? bloodcast_put_text(url.path, out, cap) : 0;
    }
}

uint64_t bloodcast_refresh(const uint8_t *file, size_t n, const uint8_t *bundle, size_t bn, const uint8_t *app, size_t an) {
    @autoreleasepool {
        if (!n || !bn || !an || memchr(file, 0, n) || memchr(bundle, 0, bn) || memchr(app, 0, an)) return 0;
        NSString *script = bloodcast_text_of(file, n);
        NSString *identifier = bloodcast_text_of(bundle, bn);
        NSString *target = bloodcast_text_of(app, an);
        if (!script.isAbsolutePath || !identifier.length || !target.isAbsolutePath) return 0;
        BOOL running = NO;
        for (NSRunningApplication *candidate in [NSRunningApplication runningApplicationsWithBundleIdentifier:identifier]) {
            if (!candidate.terminated && [candidate.bundleURL.path isEqualToString:target]) {
                running = YES;
                break;
            }
        }
        if (!running) return 0;
        NSString *source = approved_refresh(script);
        if (!source) return 0;
        // Never reopen the file after checking it. Pass the approved bytes and directory as separate arguments.
        return spawn("/bin/sh", (char *[]){"sh", "-c",
            "cd -P -- \"$2\" && export BLOODCAST_REFRESH=1 && exec /bin/sh -c \"$1\" \"$0\"",
            (char *)script.UTF8String, (char *)source.UTF8String,
            (char *)script.stringByDeletingLastPathComponent.UTF8String, NULL}, true, 1, -1);
    }
}
