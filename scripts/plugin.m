#import "../native/plugin_catalog.inc"

static int fail(NSString *reason) {
    fprintf(stderr,"%s\n",reason.UTF8String);
    return 1;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        NSFileManager *fm = NSFileManager.defaultManager;
        if (!getenv("HOME") || getenv("HOME")[0] != '/') return fail(@"Set HOME to an absolute path");
        NSString *root = [@(getenv("HOME")) stringByAppendingPathComponent:@".bloodcast"];
        NSString *packages = [root stringByAppendingPathComponent:@"plugins"];
        if (argc == 2 && [@(argv[1]) isEqual:@"list"]) {
            if (![fm fileExistsAtPath:packages]) return 0;
            NSArray *inventory = bc_installed(root);
            if (!inventory) return fail(@"Cannot read plugin directory");
            for (NSDictionary *item in inventory) {
                NSString *name = item[@"id"];
                NSString *state = item[@"state"];
                NSArray *tokens = item[@"tokens"];
                if ([state isEqual:@"enabled"] || [state isEqual:@"paused"]) {
                    for (NSUInteger i = 1; i < tokens.count; i++)
                        if (bc_name(tokens[i]) || [tokens[i] isEqual:@"--window"] || [tokens[i] isEqual:@"--selection"] || [tokens[i] isEqual:@"--text"] || [tokens[i] isEqual:@"--secret"]) state = [state stringByAppendingFormat:@" %@",tokens[i]];
                }
                printf("%s\t%s\n",name.UTF8String,state.UTF8String);
            }
            return 0;
        }
        if (argc < 3) return fail(@"Usage: scripts/plugin list | install DIR | inspect ID | enable ID DIGEST [TRIGGER ...] | pause ID|plugin:ID:COMMAND | resume ID|plugin:ID:COMMAND | disable ID");
        NSString *action = @(argv[1]), *arg = @(argv[2]);
        BOOL install = [action isEqual:@"install"];
        NSString *name = install ? arg.lastPathComponent : arg;
        if (argc == 3 && ([action isEqual:@"pause"] || [action isEqual:@"resume"])) {
            if (!bc_switch(root,name,[action isEqual:@"resume"])) return fail(@"Review the package and its approval first");
            puts("Reload Bloodcast with Cmd+R.");
            return 0;
        }
        if (!bc_name(name)) return fail(@"Invalid plugin ID");
        NSString *dir = [packages stringByAppendingPathComponent:name];
        NSString *receipt = bc_receipt(root,name);
        if ([action isEqual:@"disable"] && argc == 3) {
            if (!bc_read_approval(root,name) || ![fm removeItemAtPath:receipt error:nil])
                return fail(@"Cannot remove approval");
            puts("Disabled. Reload Bloodcast with Cmd+R.");
            return 0;
        }
        if (install && argc == 3) {
            NSString *digest = bc_package(arg,NULL);
            if (!digest) return fail(@"Invalid plugin folder or unsupported manifest");
            if (![fm createDirectoryAtPath:packages withIntermediateDirectories:YES attributes:nil error:nil]
                || !bc_dir(packages) || [fm fileExistsAtPath:receipt] || ![fm copyItemAtPath:arg toPath:dir error:nil])
                return fail(@"Cannot install plugin. Existing packages and approvals are never overwritten.");
            if (![digest isEqual:bc_package(dir,NULL)]) return fail(@"Installed files differ from source");
        } else if (!([action isEqual:@"inspect"] && argc == 3) && !([action isEqual:@"enable"] && argc >= 4))
            return fail(@"Invalid command or arguments");
        NSDictionary *m;
        NSString *digest = bc_dir(packages) ? bc_package(dir,&m) : nil;
        if (!digest) return fail(@"Missing or invalid package");
        if ([action isEqual:@"enable"]) {
            if (![digest isEqual:@(argv[3])]) return fail(@"Package changed. Inspect it again.");
            NSMutableArray *tokens = [NSMutableArray arrayWithObject:digest];
            NSArray *triggers = [(m[@"decorators"] ?: @[]) arrayByAddingObjectsFromArray:m[@"queries"] ?: @[]];
            NSArray *known = [triggers valueForKey:@"id"];
            if (!m[@"run"] && argc == 4) return fail(@"Specify at least one decorator ID to display binding hints.");
            if (m[@"textTransform"]) {
                known = @[@"--text",@"--selection"];
                if (argc != 5 || ![known containsObject:@(argv[4])])
                    return fail(@"Use --text for manual review or --selection to send selected text on invocation.");
            }
            if (m[@"secretClipboard"]) {
                if (argc != 5 || ![@(argv[4]) isEqual:@"--secret"])
                    return fail(@"Pass --secret to allow temporary local clipboard writes.");
                known = @[@"--secret"];
            }
            if (m[@"window"]) {
                if (argc != 5 || ![@(argv[4]) isEqual:@"--window"])
                    return fail(@"Pass --window to allow commands to position the focused window.");
                known = @[@"--window"];
            }
            for (int i = 4; i < argc; i++) {
                NSString *entry = @(argv[i]);
                if (![known containsObject:entry] || [tokens containsObject:entry]) return fail(@"Invalid or repeated trigger");
                [tokens addObject:entry];
            }
            NSString *parent = receipt.stringByDeletingLastPathComponent;
            if (![fm createDirectoryAtPath:parent withIntermediateDirectories:YES attributes:@{NSFilePosixPermissions:@0700} error:nil]
                || !bc_dir(parent) || ![[tokens componentsJoinedByString:@" "] writeToFile:receipt atomically:YES
                                                encoding:NSUTF8StringEncoding error:nil]) return fail(@"Cannot save approval");
            puts(bc_paused(root,name) ? "Approved. Use resume to start the plugin." : "Enabled. Reload Bloodcast with Cmd+R.");
            return 0;
        }
        NSData *pretty = [NSJSONSerialization dataWithJSONObject:m options:NSJSONWritingPrettyPrinted error:nil];
        puts([[NSString alloc] initWithData:pretty encoding:NSUTF8StringEncoding].UTF8String);
        NSString *approved = bc_read_approval(root,name);
        printf("Directory: %s\nApproval: %s\nDigest: %s\n",dir.UTF8String,(approved ?: @"none").UTF8String,digest.UTF8String);
        if (!m[@"run"]) {
            NSString *entries = [[m[@"decorators"] valueForKey:@"id"] componentsJoinedByString:@" "];
            puts("Bloodcast draws these hints locally. No program runs. Keep only the decorator IDs you want to enable.");
            printf("scripts/plugin enable %s %s %s\n",name.UTF8String,digest.UTF8String,entries.UTF8String);
            return 0;
        }
        if (m[@"textTransform"]) puts("Text access: --text requires review. --selection sends the selection immediately on invocation. Plugins may use network services.");
        if (m[@"secretClipboard"]) puts("Secret clipboard: --secret allows temporary local clipboard writes.");
        if (m[@"window"]) puts("Window access: append --window to allow moving and resizing the focused window.");
        printf("Review all files before enabling. Append each permitted decorator or query ID to this command:\nscripts/plugin enable %s %s%s\n",name.UTF8String,digest.UTF8String,m[@"textTransform"] ? " --text" : m[@"window"] ? " --window" : m[@"secretClipboard"] ? " --secret" : "");
        return 0;
    }
}
