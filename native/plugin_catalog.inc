#include <unistd.h>
#include <errno.h>
#import <Foundation/Foundation.h>
#import <CommonCrypto/CommonDigest.h>
#include <sys/stat.h>

static BOOL bc_fields(id obj, NSArray *allowed) {
    if (![obj isKindOfClass:NSDictionary.class]) return NO;
    for (NSString *key in obj) if (![allowed containsObject:key]) return NO;
    return YES;
}

static BOOL bc_list(id a, NSUInteger min, NSUInteger max) {
    return [a isKindOfClass:NSArray.class] && [a count] >= min && [a count] <= max;
}

static BOOL bc_int(id v, int lo, int hi) {
    return [v isKindOfClass:NSNumber.class] && CFGetTypeID((__bridge CFTypeRef)v) != CFBooleanGetTypeID()
        && [v doubleValue] == [v intValue] && [v intValue] >= lo && [v intValue] <= hi;
}

static BOOL bc_label(id s, NSUInteger limit) {
    return [s isKindOfClass:NSString.class] && [s length] <= limit
        && [s stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet].length
        && [s rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].location == NSNotFound
        && [s rangeOfCharacterFromSet:NSCharacterSet.newlineCharacterSet].location == NSNotFound;
}

static BOOL bc_matches(id s, NSString *pattern) {
    return bc_label(s, 255) && [s rangeOfString:pattern options:NSRegularExpressionSearch].location == 0;
}

static BOOL bc_name(id s) { return bc_matches(s, @"^[a-z][a-z0-9-]{0,47}$"); }

static NSUInteger bc_keys(id obj) {
    NSUInteger count = 0;
    if ([obj isKindOfClass:NSDictionary.class]) {
        count = [obj count];
        obj = [obj allValues];
    }
    if ([obj isKindOfClass:NSArray.class]) for (id child in obj) count += bc_keys(child);
    return count;
}

static NSDictionary *bc_json(NSData *bytes) {
    if (!bytes.length || ![[NSString alloc] initWithData:bytes encoding:NSUTF8StringEncoding]) return nil;
    // Foundation collapses duplicate keys. Count member separators before decoding.
    const uint8_t *p = bytes.bytes;
    NSUInteger keys = 0, depth = 0;
    BOOL quoted = NO;
    for (NSUInteger i = 0; i < bytes.length; i++) {
        if (!p[i]) return nil;
        if (quoted && p[i] == '\\') { i++; continue; }
        if (p[i] == '"') quoted = !quoted;
        if (quoted) continue;
        if (p[i] == ':') keys++;
        if ((p[i] == '[' || p[i] == '{') && ++depth > 10) return nil;
        if (p[i] == ']' || p[i] == '}') depth--;
    }
    id obj = [NSJSONSerialization JSONObjectWithData:bytes options:0 error:nil];
    return [obj isKindOfClass:NSDictionary.class] && bc_keys(obj) == keys ? obj : nil;
}

static BOOL bc_currency_pattern(NSArray *parts) {
    return [parts isEqual:@[@"<decimal>",@"<code3>",@"in|to",@"<code3>"]];
}

static BOOL bc_source(NSDictionary *source) {
    if (!bc_fields(source,@[@"title",@"url"]) || !bc_label(source[@"title"],64)
        || !bc_label(source[@"url"],256)) return NO;
    NSString *url = source[@"url"];
    if (![url hasPrefix:@"https://"] || [url containsString:@"\\"]
        || [url rangeOfCharacterFromSet:NSCharacterSet.whitespaceCharacterSet].location != NSNotFound) return NO;
    NSURLComponents *parts = [NSURLComponents componentsWithString:url];
    if (!parts.URL || parts.user || parts.password || parts.port) return NO;
    NSString *host = parts.host.lowercaseString;
    if (!bc_matches(host,@"^([a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?\\.)+[a-z]{2,63}$")) return NO;
    NSString *suffix = [host componentsSeparatedByString:@"."].lastObject;
    return ![@[@"localhost",@"local",@"internal",@"invalid",@"test",@"home",@"lan",@"arpa"] containsObject:suffix];
}

static BOOL bc_query_manifest(NSDictionary *m, NSMutableSet *ids) {
    if (m[@"source"] && (!m[@"queries"] || !bc_source(m[@"source"]))) return NO;
    if (m[@"queries"] && !bc_list(m[@"queries"],1,8)) return NO;
    BOOL currency = NO;
    for (NSDictionary *entry in m[@"queries"]) {
        if (!bc_fields(entry,@[@"id",@"match"]) || !bc_name(entry[@"id"])
            || [ids containsObject:entry[@"id"]] || !bc_list(entry[@"match"],2,8)) return NO;
        [ids addObject:entry[@"id"]];
        BOOL literal = NO;
        for (id part in entry[@"match"]) {
            if ([part isEqual:@"<decimal>"] || [part isEqual:@"<code3>"]) continue;
            if (!bc_matches(part,@"^[a-z]+(\\|[a-z]+)*$")) return NO;
            literal = YES;
        }
        if (!literal) return NO;
        if (bc_currency_pattern(entry[@"match"])) currency = YES;
    }
    NSArray *codes = m[@"currencies"];
    if (!codes) return YES;
    if (!currency || !bc_list(codes,1,256)) return NO;
    for (id code in codes) if (!bc_matches(code,@"^[A-Z]{3}$")) return NO;
    return [NSSet setWithArray:codes].count == codes.count;
}

static BOOL bc_preference_integer(id value, int lo, int hi) {
    return bc_int(value,lo,hi) && !CFNumberIsFloatType((__bridge CFNumberRef)value);
}

static NSArray *bc_preference_options(NSDictionary *m, NSDictionary *field) {
    return field[@"optionsFrom"] ? m[@"currencies"] : field[@"options"];
}

static BOOL bc_preference_value(NSDictionary *m, NSDictionary *field, id value) {
    NSString *type = field[@"type"];
    if ([type isEqual:@"boolean"])
        return value && CFGetTypeID((__bridge CFTypeRef)value) == CFBooleanGetTypeID();
    if ([type isEqual:@"number"])
        return bc_preference_integer(value,[field[@"min"] intValue],[field[@"max"] intValue]);
    if ([type isEqual:@"text"])
        return [value isKindOfClass:NSString.class] && [value length] <= 1024
            && [value rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].location == NSNotFound
            && [value rangeOfCharacterFromSet:NSCharacterSet.newlineCharacterSet].location == NSNotFound;
    NSArray *options = bc_preference_options(m,field);
    if ([type isEqual:@"select"]) return value && [options containsObject:value];
    if (![type isEqual:@"multiselect"] || !bc_list(value,0,options.count)) return NO;
    for (id option in value) if (![options containsObject:option]) return NO;
    return [NSSet setWithArray:value].count == [value count];
}

static BOOL bc_preference_manifest(NSDictionary *m) {
    if (!m[@"preferences"]) return YES;
    if (!bc_list(m[@"preferences"],1,32)) return NO;
    NSMutableSet *ids = [NSMutableSet set];
    for (NSDictionary *field in m[@"preferences"]) {
        if (!bc_fields(field,@[@"id",@"title",@"type",@"default",@"min",@"max",@"options",@"optionsFrom"])
            || !bc_matches(field[@"id"],@"^[a-z][a-zA-Z0-9-]{0,47}$")
            || [ids containsObject:field[@"id"]] || !bc_label(field[@"title"],100)) return NO;
        [ids addObject:field[@"id"]];
        NSString *type = field[@"type"];
        if ([type isEqual:@"number"]) {
            if (!bc_preference_integer(field[@"min"],INT_MIN,INT_MAX)
                || !bc_preference_integer(field[@"max"],[field[@"min"] intValue],INT_MAX)) return NO;
        } else if (field[@"min"] || field[@"max"]) return NO;
        if ([type isEqual:@"select"] || [type isEqual:@"multiselect"]) {
            if (field[@"optionsFrom"] && (![field[@"optionsFrom"] isEqual:@"currencies"] || field[@"options"])) return NO;
            NSArray *options = bc_preference_options(m,field);
            if (!bc_list(options,1,256) || [NSSet setWithArray:options].count != options.count) return NO;
            for (NSString *option in options) if (!bc_label(option,64) || [option containsString:@"|"]) return NO;
        } else if (field[@"options"] || field[@"optionsFrom"]) return NO;
        if (!bc_preference_value(m,field,field[@"default"])) return NO;
    }
    return YES;
}

static BOOL bc_binding_manifest(NSDictionary *m) {
    if (!bc_fields(m,@[@"protocol",@"id",@"decorators"]) || !bc_list(m[@"decorators"],1,8)) return NO;
    NSMutableSet *ids = [NSMutableSet set];
    for (NSDictionary *entry in m[@"decorators"]) {
        if (!bc_fields(entry,@[@"id",@"target",@"source",@"position",@"type"])
            || !bc_name(entry[@"id"]) || [ids containsObject:entry[@"id"]] || ![entry[@"target"] isEqual:@"*"]) return NO;
        [ids addObject:entry[@"id"]];
        BOOL alias = [entry[@"source"] isEqual:@"binding.alias"] && [entry[@"position"] isEqual:@"afterTitle"]
            && [entry[@"type"] isEqual:@"badge"];
        BOOL shortcut = [entry[@"source"] isEqual:@"binding.shortcut"] && [entry[@"position"] isEqual:@"trailing"]
            && [entry[@"type"] isEqual:@"keycaps"];
        if (!alias && !shortcut) return NO;
    }
    return YES;
}

static BOOL bc_manifest(NSDictionary *m, NSString *name) {
    if (!bc_int(m[@"protocol"],1,1) || !bc_name(name) || ![m[@"id"] isEqual:name]) return NO;
    if (!m[@"run"]) return bc_binding_manifest(m);
    if (!bc_fields(m, @[@"protocol",@"id",@"run",@"iconBundle",@"commands",@"decorators",@"queries",@"currencies",@"source",@"preferences",@"window",@"secretClipboard",@"textTransform"])
        || (m[@"iconBundle"] && !bc_matches(m[@"iconBundle"],@"^[A-Za-z0-9.-]+$"))
        || !bc_list(m[@"run"],1,16) || (!m[@"commands"] && !m[@"decorators"] && !m[@"queries"])) return NO;
    if (m[@"window"] && (![m[@"window"] isEqual:@YES] ||
        CFGetTypeID((__bridge CFTypeRef)m[@"window"]) != CFBooleanGetTypeID() ||
        !m[@"commands"] || m[@"queries"] || m[@"decorators"] || m[@"iconBundle"])) return NO;
    if (m[@"secretClipboard"] && (![m[@"secretClipboard"] isEqual:@YES] ||
        CFGetTypeID((__bridge CFTypeRef)m[@"secretClipboard"]) != CFBooleanGetTypeID() ||
        !m[@"commands"] || m[@"window"] || m[@"queries"] || m[@"decorators"])) return NO;
    if (m[@"textTransform"] && (![m[@"textTransform"] isEqual:@YES] ||
        CFGetTypeID((__bridge CFTypeRef)m[@"textTransform"]) != CFBooleanGetTypeID() ||
        !m[@"commands"] || m[@"window"] || m[@"secretClipboard"] || m[@"queries"] || m[@"decorators"])) return NO;
    for (id s in m[@"run"]) if (!bc_label(s,1024)) return NO;
    NSString *exe = m[@"run"][0];
    if (![exe hasPrefix:@"/"] && !bc_matches(exe, @"^\\./[a-zA-Z0-9_-][a-zA-Z0-9._-]*$")) return NO;
    NSMutableSet *ids = [NSMutableSet set];
    for (NSString *group in @[@"commands",@"decorators"]) {
        BOOL command = [group isEqual:@"commands"];
        if (m[group] && !bc_list(m[group],1,command ? 64 : 8)) return NO;
        for (NSDictionary *entry in m[group]) {
            if (!bc_fields(entry, command ? @[@"id",@"title",@"confirm",@"suggestedAlias",@"suggestedShortcut",@"numberArgument",@"presentation"] : @[@"id",@"bundle",@"intervalSec",@"ttlSec"])
                || !bc_name(entry[@"id"]) || [ids containsObject:entry[@"id"]]) return NO;
            [ids addObject:entry[@"id"]];
            if (command) {
                id presentation = entry[@"presentation"];
                if (presentation) {
                    if (![@[@"silent",@"result"] containsObject:presentation]) return NO;
                    if (m[@"textTransform"] && ![presentation isEqual:@"result"]) return NO;
                    if ((m[@"window"] || m[@"secretClipboard"]) && ![presentation isEqual:@"silent"]) return NO;
                }
                NSString *alias = entry[@"suggestedAlias"], *keys = entry[@"suggestedShortcut"];
                if ((alias && (!bc_label(alias,40) || [alias lengthOfBytesUsingEncoding:NSUTF8StringEncoding] > 40))
                    || (keys && !bc_label(keys,64))) return NO;
                id number = entry[@"numberArgument"];
                if (number && (m[@"window"] || m[@"textTransform"] || ![number isEqual:@YES] ||
                    CFGetTypeID((__bridge CFTypeRef)number) != CFBooleanGetTypeID())) return NO;
                id confirm = entry[@"confirm"];
                if (!bc_label(entry[@"title"],100) || (confirm && ![confirm isKindOfClass:NSNumber.class])
                    || (confirm && CFGetTypeID((__bridge CFTypeRef)confirm) != CFBooleanGetTypeID())) return NO;
            } else if (!bc_matches(entry[@"bundle"],@"^[A-Za-z0-9.-]+$")
                       || !bc_int(entry[@"intervalSec"],5,3600)
                       || !bc_int(entry[@"ttlSec"],[entry[@"intervalSec"] intValue],7200)) return NO;
        }
    }
    return bc_query_manifest(m,ids) && bc_preference_manifest(m);
}

static BOOL bc_dir(NSString *dir) {
    struct stat s;
    return !lstat(dir.fileSystemRepresentation,&s) && S_ISDIR(s.st_mode);
}

static NSString *bc_digest(NSData *bytes) {
    unsigned char hash[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(bytes.bytes, (CC_LONG)bytes.length, hash);
    NSMutableString *hex = [NSMutableString string];
    for (int i = 0; i < CC_SHA256_DIGEST_LENGTH; i++) [hex appendFormat:@"%02x", hash[i]];
    return hex;
}

static NSString *bc_scan_package(NSString *dir, NSDictionary **manifest) {
    if (!bc_dir(dir)) return nil;
    NSArray *files = [NSFileManager.defaultManager contentsOfDirectoryAtPath:dir error:nil];
    if (!bc_list(files,1,32)) return nil;
    NSMutableData *index = [NSMutableData data];
    NSUInteger remaining = 1024 * 1024;
    NSDictionary *m = nil;
    for (NSString *file in [files sortedArrayUsingSelector:@selector(compare:)]) {
        if (!bc_matches(file,@"^[a-zA-Z0-9_-][a-zA-Z0-9._-]*$")) return nil;
        NSString *item = [dir stringByAppendingPathComponent:file];
        struct stat st;
        if (lstat(item.fileSystemRepresentation,&st) || !S_ISREG(st.st_mode) || st.st_size > (off_t)remaining) return nil;
        NSData *bytes = [NSData dataWithContentsOfFile:item];
        if (!bytes || bytes.length > remaining) return nil;
        remaining -= bytes.length;
        if (manifest && [file isEqual:@"plugin.json"]) m = bc_json(bytes);
        NSString *line = [NSString stringWithFormat:@"%@\n%@\n",file,bc_digest(bytes)];
        [index appendData:[line dataUsingEncoding:NSUTF8StringEncoding]];
    }
    // A running plugin already has a validated manifest. Recheck every byte against its approved digest.
    if (!manifest) return bc_digest(index);
    if (!bc_manifest(m,dir.lastPathComponent)) return nil;
    NSString *exe = m[@"run"][0];
    if ([exe hasPrefix:@"./"] && ![files containsObject:[exe substringFromIndex:2]]) return nil;
    *manifest = m;
    return bc_digest(index);
}

static NSString *bc_package(NSString *dir, NSDictionary **manifest) {
    NSDictionary *checked = nil;
    NSString *digest = bc_scan_package(dir,&checked);
    if (manifest) *manifest = checked;
    return digest;
}

static NSString *bc_receipt(NSString *root, NSString *name) {
    return [[root stringByAppendingPathComponent:@"approved-plugins"] stringByAppendingPathComponent:name];
}

static NSString *bc_read_approval(NSString *root, NSString *name) {
    NSString *file = bc_receipt(root,name);
    struct stat st;
    if (!bc_dir(file.stringByDeletingLastPathComponent) || lstat(file.fileSystemRepresentation,&st)
        || !S_ISREG(st.st_mode) || st.st_size > 1024) return nil;
    return [NSString stringWithContentsOfFile:file encoding:NSUTF8StringEncoding error:nil];
}

static NSString *bc_pause_file(NSString *root, NSString *key) {
    return [[root stringByAppendingPathComponent:@"paused-plugins"] stringByAppendingPathComponent:key];
}

static BOOL bc_paused(NSString *root, NSString *key) {
    struct stat st;
    return lstat(bc_pause_file(root,key).fileSystemRepresentation,&st) == 0 || errno != ENOENT;
}

static NSArray *bc_installed(NSString *root) {
    NSString *dir = [root stringByAppendingPathComponent:@"plugins"];
    if (!bc_dir(dir)) return nil;
    NSArray *names = [NSFileManager.defaultManager contentsOfDirectoryAtPath:dir error:nil];
    if (!names) return nil;
    NSMutableArray *packages = [NSMutableArray array];
    for (NSString *name in [names sortedArrayUsingSelector:@selector(compare:)]) {
        if (bc_name(name)) [packages addObject:name];
    }
    // Keep discovery order stable even if a later package finishes first.
    NSArray *ordered = [packages copy];
    dispatch_apply(ordered.count, DISPATCH_APPLY_AUTO, ^(size_t i) {
        @autoreleasepool {
            NSString *name = ordered[i];
            NSString *folder = [dir stringByAppendingPathComponent:name];
            NSDictionary *manifest = nil;
            NSString *digest = bc_package(folder,&manifest);
            NSString *approval = bc_read_approval(root,name);
            NSArray *tokens = [approval componentsSeparatedByString:@" "];
            NSString *state = !digest ? @"invalid" : !approval ? @"disabled" :
                ![digest isEqual:tokens.firstObject] ? @"changed" :
                bc_paused(root,name) ? @"paused" : @"enabled";
            NSDictionary *item = @{@"id":name,@"dir":folder,@"state":state,
                @"manifest":manifest ?: @{},@"approval":approval ?: @"",@"tokens":tokens ?: @[]};
            @synchronized (packages) { packages[i] = item; }
        }
    });
    return packages;
}

static BOOL bc_switch(NSString *root, NSString *key, BOOL enabled) {
    NSArray *parts = [key componentsSeparatedByString:@":"];
    BOOL command = parts.count == 3 && [parts[0] isEqual:@"plugin"] && bc_name(parts[2]);
    NSString *name = command ? parts[1] : key;
    if (!bc_name(name)) return NO;
    NSString *packages = [root stringByAppendingPathComponent:@"plugins"];
    if (!bc_dir(packages)) return NO;
    NSDictionary *manifest = nil;
    NSString *digest = bc_package([packages stringByAppendingPathComponent:name],&manifest);
    if (command && (bc_paused(root,name) || ![[manifest[@"commands"] valueForKey:@"id"] containsObject:parts[2]])) return NO;
    NSString *approval = bc_read_approval(root,name);
    if (![digest isEqual:[approval componentsSeparatedByString:@" "].firstObject]) return NO;
    NSString *file = bc_pause_file(root,key);
    NSString *dir = file.stringByDeletingLastPathComponent;
    NSFileManager *fm = NSFileManager.defaultManager;
    if (!enabled && ![fm createDirectoryAtPath:dir withIntermediateDirectories:YES
            attributes:@{NSFilePosixPermissions:@0700} error:nil]) return NO;
    if (!bc_paused(root,key) && enabled) return YES;
    if (!bc_dir(dir)) return NO;
    if (enabled) return unlink(file.fileSystemRepresentation) == 0;
    return [NSData.data writeToFile:file options:NSDataWritingAtomic error:nil];
}
