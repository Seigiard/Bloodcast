// Keep directory descriptors through the rename. A symlink in plugin-data must never
// redirect a settings edit into a different directory.
static int bc_settings_dir(BCPlugin *p, BOOL create) {
    int flags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
    int dir = open(p.root.fileSystemRepresentation,flags);
    if (dir < 0) return -1;
    for (NSString *part in @[@"plugin-data",p.name]) {
        const char *name = part.fileSystemRepresentation;
        if (create && mkdirat(dir,name,0700) && errno != EEXIST) {
            close(dir);
            return -1;
        }
        int child = openat(dir,name,flags);
        int error = errno;
        close(dir);
        if (child < 0) {
            errno = error;
            return -1;
        }
        dir = child;
    }
    return dir;
}

static const NSUInteger bc_settings_limit = 1024 * 1024;

// An absent file means defaults. A malformed or unreadable file must survive edits.
static NSDictionary *bc_read_settings(int dir, NSString **digest) {
    int fd = openat(dir,"settings.json",O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        if (errno != ENOENT) return nil;
        *digest = @"";
        return @{};
    }
    struct stat st;
    BOOL valid = !fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size <= (off_t)bc_settings_limit;
    NSMutableData *data = [NSMutableData data];
    while (valid) {
        uint8_t bytes[8192];
        ssize_t n = read(fd,bytes,sizeof(bytes));
        if (n == 0) break;
        if (n < 0 && errno == EINTR) continue;
        valid = n > 0 && data.length + n <= bc_settings_limit;
        if (valid) [data appendBytes:bytes length:n];
    }
    close(fd);
    if (!valid) return nil;
    *digest = bc_digest(data);
    return bc_json(data);
}

static BOOL bc_write_settings(int dir, NSData *bytes, NSString *original) {
    NSString *temp = [@".settings-" stringByAppendingString:NSUUID.UUID.UUIDString];
    const char *name = temp.fileSystemRepresentation;
    int fd = openat(dir,name,O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC,0600);
    if (fd < 0) return NO;
    size_t written = 0;
    while (written < bytes.length) {
        ssize_t n = write(fd,(const uint8_t *)bytes.bytes + written,bytes.length - written);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        written += n;
    }
    // A user may edit settings.json in a text editor while the pane is open.
    NSString *current;
    BOOL ok = !close(fd) && written == bytes.length && bc_read_settings(dir,&current)
        && [original isEqual:current] && (!original.length || !faccessat(dir,"settings.json",W_OK,AT_SYMLINK_NOFOLLOW))
        && !renameat(dir,name,dir,"settings.json");
    if (!ok) unlinkat(dir,name,0);
    return ok;
}

static NSString *bc_preference_text(id value) {
    if ([value isKindOfClass:NSArray.class]) return [value componentsJoinedByString:@"|"];
    if (CFGetTypeID((__bridge CFTypeRef)value) == CFBooleanGetTypeID()) return [value boolValue] ? @"true" : @"false";
    return [value description];
}

static NSString *bc_preference_rows(BCPlugin *p) {
    int dir = bc_settings_dir(p,NO);
    NSString *digest = @"";
    NSDictionary *saved = dir < 0 ? (errno == ENOENT ? @{} : nil) : bc_read_settings(dir,&digest);
    if (dir >= 0) close(dir);
    if (!saved) return nil;
    NSMutableString *rows = [NSMutableString string];
    for (NSDictionary *field in p.manifest[@"preferences"]) {
        id value = saved[field[@"id"]] ?: field[@"default"];
        if (!bc_preference_value(p.manifest,field,value)) return nil;
        NSArray *options = bc_preference_options(p.manifest,field);
        [rows appendFormat:@"%@\t%@\t%@\t%@\t%@\t%@\t%@\t%@\t%@\n",p.name,field[@"id"],field[@"type"],
            field[@"title"],bc_preference_text(value),field[@"min"] ?: @"",field[@"max"] ?: @"",
            [options componentsJoinedByString:@"|"] ?: @"",bc_preference_text(field[@"default"])];
    }
    p.settingsDigest = digest;
    return rows;
}

uint64_t bloodcast_preferences_load(uint8_t *out, size_t cap) {
    NSMutableString *rows = [NSMutableString string];
    NSString *overflow = @"!Plugin settings exceed the size limit\n";
    NSUInteger used = 0;
    BOOL full = NO;
    for (BCPlugin *p in bc_plugins) {
        p.settingsDigest = nil;
        if (p.disabled) continue;
        NSMutableString *hints = [NSMutableString string];
        for (NSDictionary *cmd in p.manifest[@"commands"]) {
            NSString *alias = cmd[@"suggestedAlias"], *keys = cmd[@"suggestedShortcut"];
            if (alias || keys) [hints appendFormat:@"@suggest\tplugin:%@:%@\t%@\t%@\n",p.name,cmd[@"id"],alias ?: @"",keys ?: @""];
        }
        if (!hints.length && !p.manifest[@"preferences"]) continue;
        NSString *fields = @"";
        if (!bc_still_approved(p)) {
            fields = [NSString stringWithFormat:@"!Review changed or disabled plugin %@\n",p.name];
            [hints setString:@""];
        } else if (p.manifest[@"preferences"]) {
            fields = bc_preference_rows(p) ?:
                [NSString stringWithFormat:@"!Check %@/settings.json and reload with Cmd+R.\n",p.name];
        }
        // Never publish half a form. A large plugin should not hide smaller ones.
        NSUInteger size = [fields lengthOfBytesUsingEncoding:NSUTF8StringEncoding]
            + [hints lengthOfBytesUsingEncoding:NSUTF8StringEncoding];
        if (used + size + overflow.length > cap) {
            p.settingsDigest = nil;
            full = YES;
            continue;
        }
        used += size;
        [rows appendString:fields];
        [rows appendString:hints];
    }
    if (full) [rows appendString:overflow];
    return put_text(rows,out,cap);
}

static id bc_parse_preference(NSDictionary *field, NSString *text) {
    NSString *type = field[@"type"];
    if ([type isEqual:@"boolean"]) return [text isEqual:@"true"] ? @YES : [text isEqual:@"false"] ? @NO : nil;
    if ([type isEqual:@"number"]) {
        if (!bc_matches(text,@"^-?[0-9]{1,10}$")) return nil;
        return @(text.longLongValue);
    }
    if ([type isEqual:@"multiselect"]) return text.length ? [text componentsSeparatedByString:@"|"] : @[];
    return text;
}

static BOOL bc_save_preferences(BCPlugin *p, NSArray *lines) {
    NSArray *fields = p.manifest[@"preferences"];
    BOOL reset = lines.count == 1;
    if (!reset && lines.count != fields.count + 1) return NO;
    NSMutableDictionary *edits = [NSMutableDictionary dictionary];
    for (NSUInteger i = 1; i < lines.count; i++) {
        NSArray *pair = [lines[i] componentsSeparatedByString:@"\t"];
        if (pair.count != 2 || edits[pair[0]]) return NO;
        edits[pair[0]] = pair[1];
    }
    for (NSDictionary *field in fields) {
        NSString *key = field[@"id"];
        if (reset) continue;
        if (!edits[key]) return NO;
        id value = bc_parse_preference(field,edits[key]);
        if (!bc_preference_value(p.manifest,field,value)) return NO;
        edits[key] = value;
    }
    int dir = bc_settings_dir(p,YES);
    if (dir < 0) return NO;
    NSString *digest;
    NSMutableDictionary *settings = [bc_read_settings(dir,&digest) mutableCopy];
    BOOL ok = NO;
    if (settings && [p.settingsDigest isEqual:digest]) {
        if (reset) [settings removeObjectsForKeys:[fields valueForKey:@"id"]];
        else [settings addEntriesFromDictionary:edits];
        NSData *bytes = [NSJSONSerialization dataWithJSONObject:settings
            options:NSJSONWritingPrettyPrinted | NSJSONWritingSortedKeys error:nil];
        ok = bytes.length && bytes.length <= bc_settings_limit && bc_write_settings(dir,bytes,digest);
        if (ok) p.settingsDigest = bc_digest(bytes);
    }
    close(dir);
    return ok;
}

uint64_t bloodcast_preferences_save(const uint8_t *data, size_t len) {
    if (!len || len > bc_settings_limit) return 0;
    NSString *text = text_of(data,len);
    if ([text hasSuffix:@"\n"]) text = [text substringToIndex:text.length - 1];
    NSArray *lines = [text componentsSeparatedByString:@"\n"];
    for (BCPlugin *p in bc_plugins) {
        if (![p.name isEqual:lines.firstObject]) continue;
        if (!p.settingsDigest || p.disabled || !bc_still_approved(p) || !bc_save_preferences(p,lines)) return 0;
        if (p.reading || (bc_request.plugin == p && bc_request.running)) p.cancelled = YES;
        if (bc_request.plugin == p) bc_request = nil;
        bc_last_search = nil;
        for (BCDecoration *d in p.decorators) {
            bc_clear(d);
            d.due = 0;
        }
        return 1;
    }
    return 0;
}
