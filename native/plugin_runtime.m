#include "plugin_catalog.inc"
#include "plugin_runner.inc"
#include "plugin_platform.h"
#include "utf8.h"

static BOOL bc_valid_frame(NSDictionary *r, CGRect area) {
    return bc_fields(r,@[@"v",@"id",@"kind",@"x",@"y",@"width",@"height",@"anchor"])
        && bc_preference_integer(r[@"anchor"],0,2)
        && bc_preference_integer(r[@"x"],0,area.size.width)
        && bc_preference_integer(r[@"y"],0,area.size.height)
        && bc_preference_integer(r[@"width"],1,area.size.width - [r[@"x"] intValue])
        && bc_preference_integer(r[@"height"],1,area.size.height - [r[@"y"] intValue]);
}

static BOOL bc_secret_reply(NSDictionary *reply, NSString *rid) {
    return bc_fields(reply,@[@"v",@"id",@"kind",@"value",@"seconds"]) &&
        bc_int(reply[@"v"],1,1) && [rid isEqual:reply[@"id"]] && [reply[@"kind"] isEqual:@"secret"] &&
        bc_label(reply[@"value"],1024) && bc_preference_integer(reply[@"seconds"],5,600);
}

@interface BCDecoration : NSObject
@property NSDictionary *spec;
@property NSString *target;
@property NSArray *items;
@property double due, expires;
@end
@implementation BCDecoration
@end

@interface BCPlugin : NSObject
@property NSString *root, *dir, *approval, *name;
@property NSArray *args, *decorators, *queries;
@property NSSet *currencies, *resultEntries;
@property NSDictionary *source, *manifest;
@property NSString *settingsDigest;
@property NSMutableArray *queue;
@property BCDecoration *reading;
@property BOOL busy, disabled;
@property (atomic) BOOL cancelled;
@end
@implementation BCPlugin
@end

// Only the cancellation flag crosses threads. A reload replaces all plugin objects.
static NSMutableArray<BCPlugin *> *bc_plugins;
static NSMutableDictionary<NSString *, BCPlugin *> *bc_commands;
static NSMutableArray<NSString *> *bc_notices;
static NSMutableDictionary<NSString *, NSString *> *bc_changes;
static NSString *bc_visible;
static double bc_check_at;
static NSUInteger bc_active;
static uint64_t bc_serial;

#include "plugin_query.inc"
#include "transform.inc"

static void bc_notice(NSString *kind, NSString *message) {
    if (bc_notices.count >= 64) [bc_notices removeObjectAtIndex:0];
    [bc_notices addObject:[NSString stringWithFormat:@"%@\t%@\n",kind,message]];
}

static BOOL bc_reply(NSDictionary *r, NSString *rid, BCPluginOperation operation, BCWindowRequest *window) {
    if (!bc_int(r[@"v"],1,1) || ![rid isEqual:r[@"id"]]) return NO;
    if (window && ![r[@"kind"] isEqual:@"error"]) {
        if ([r[@"kind"] isEqual:@"restore"]) return bc_fields(r,@[@"v",@"id",@"kind"]);
        return [r[@"kind"] isEqual:@"frame"] && bc_valid_frame(r,window.area);
    }
    if ([@"error" isEqual:r[@"kind"]] || (operation == BCInvoke && [@"done" isEqual:r[@"kind"]])) {
        return bc_fields(r,@[@"v",@"id",@"kind",@"message"])
            && (([r[@"kind"] isEqual:@"done"] && !r[@"message"]) || bc_label(r[@"message"],256));
    }
    if (operation == BCTransform) {
        return [r[@"kind"] isEqual:@"text"] && bc_fields(r,@[@"v",@"id",@"kind",@"text"])
            && [r[@"text"] isKindOfClass:NSString.class]
            && [r[@"text"] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet].length;
    }
    if (operation == BCQuery) return bc_query_reply(r);
    if (operation == BCInvoke || ![r[@"kind"] isEqual:@"status"] || !bc_fields(r,@[@"v",@"id",@"kind",@"items"])
        || !bc_list(r[@"items"],0,8)) return NO;
    for (NSDictionary *item in r[@"items"]) {
        if (!bc_fields(item,@[@"kind",@"text",@"priority"]) || !bc_label(item[@"text"],256)
            || !bc_int(item[@"priority"],0,100) || ![@[@"text",@"badge",@"icon",@"counter"] containsObject:item[@"kind"]])
            return NO;
    }
    return YES;
}

static void bc_publish(NSString *target) {
    if (!target) return;
    NSMutableArray *items = [NSMutableArray array];
    for (BCPlugin *plugin in bc_plugins) {
        for (BCDecoration *d in plugin.decorators)
            if ([d.target isEqual:target] && d.items) [items addObjectsFromArray:d.items];
    }
    [items sortWithOptions:NSSortStable usingComparator:^NSComparisonResult(NSDictionary *a, NSDictionary *b) {
        return [b[@"priority"] compare:a[@"priority"]];
    }];
    NSMutableString *event = [NSMutableString stringWithFormat:@"status\tapp:%@\n",target];
    for (NSUInteger i = 0; i < MIN(16,items.count); i++) {
        NSDictionary *v = items[i];
        [event appendFormat:@"%@\t%d\t%@\n",v[@"kind"],[v[@"priority"] intValue],v[@"text"]];
    }
    bc_changes[target] = event;
}

static void bc_clear(BCDecoration *d) {
    if (!d.items) return;
    d.items = nil;
    bc_publish(d.target);
}

static BOOL bc_still_approved(BCPlugin *plugin) {
    NSString *digest = [plugin.approval componentsSeparatedByString:@" "].firstObject;
    return !bc_paused(plugin.root,plugin.name)
        && bc_dir(plugin.dir.stringByDeletingLastPathComponent)
        && [plugin.approval isEqual:bc_read_approval(plugin.root,plugin.name)]
        && [digest isEqual:bc_scan_package(plugin.dir,NULL)];
}

#include "plugin_preferences.inc"

static void bc_start(BCPlugin *plugin, NSString *entry, BCDecoration *read, BCSearchRequest *query, BCWindowRequest *window, NSNumber *number, BCTransformSession *session, double now) {
    bc_active++;
    plugin.busy = YES;
    plugin.reading = read;
    plugin.cancelled = NO;
    if (read) read.due = now + [read.spec[@"intervalSec"] intValue];
    NSString *rid = [NSString stringWithFormat:@"%llu",++bc_serial];
    BCPluginOperation operation = session ? BCTransform : query ? BCQuery : read ? BCDecorate : BCInvoke;
    NSString *op = query ? @"query" : read ? @"decorate" : @"invoke";
    NSMutableDictionary *request = [@{@"v":@1,@"id":rid,@"op":op,@"entry":entry} mutableCopy];
    if (session) request[@"text"] = session.source.text;
    if (number) request[@"number"] = number;
    BOOL secret = plugin.manifest[@"secretClipboard"] != nil;
    NSInteger stamp = secret ? bc_board_stamp() : -1;
    if (window) {
        request[@"window"] = @{@"width":@((int)window.area.size.width),
                               @"height":@((int)window.area.size.height),@"repeat":@(window.repeat)};
    }
    if (query) {
        query.running = YES;
        request[@"tokens"] = query.tokens;
    }
    NSMutableData *input = [[NSJSONSerialization dataWithJSONObject:request options:0 error:nil] mutableCopy];
    [input appendBytes:"\n" length:1];
    NSString *dataDir = [[plugin.root stringByAppendingPathComponent:@"plugin-data"] stringByAppendingPathComponent:plugin.name];
    BOOL (^cancelled)(void) = ^BOOL{ return plugin.cancelled || session.cancelled; };
    void (^finish)(NSData *,NSString *) = ^(NSData *output, NSString *error) {
        bc_active--;
        plugin.busy = NO;
        plugin.reading = nil;
        query.running = NO;
        if (!cancelled() && (!query || query == bc_request)) {
            NSDictionary *r = bc_json(output);
            NSString *message = nil;
            if (secret && !error) {
                if (!bc_secret_reply(r,rid) || !bc_still_approved(plugin)) {
                    error = @"Could not generate a secret. Check the length and character groups.";
                } else if (!bc_store_secret(stamp,r[@"value"],[r[@"seconds"] intValue])) {
                    error = @"Clipboard changed or unavailable. Try again.";
                }
            } else if (!error) {
                if (!bc_reply(r,rid,operation,window)) error = @"Invalid plugin response";
                else if ([r[@"kind"] isEqual:@"error"]) error = r[@"message"];
                else message = r[@"message"];
            }
            if (session) {
                if (!bc_still_approved(plugin)) error = @"Plugin changed or disabled";
                [session finish:r[@"text"] error:error];
                bc_wake();
                return;
            }
            if (window && !error) {
                BCWindowAction action = {
                    .restore = [r[@"kind"] isEqual:@"restore"],
                    .frame = CGRectMake([r[@"x"] intValue], [r[@"y"] intValue],
                                        [r[@"width"] intValue], [r[@"height"] intValue]),
                    .anchor = [r[@"anchor"] unsignedIntegerValue]
                };
                error = bc_still_approved(plugin) ? bc_apply_window(window,action) : @"Window plugin changed or disabled";
            }
            if (query) {
                query.event = error ? [NSString stringWithFormat:@"error\t%@\n",error] : bc_result_event(plugin.source,r[@"items"]);
            } else if (!read) {
                if (error) bc_notice(@"error",error);
                else if ([plugin.resultEntries containsObject:entry]) bc_notice(@"done",message ?: @"");
                for (BCDecoration *d in plugin.decorators) d.due = 0;
            } else if (!error) {
                read.expires = NSProcessInfo.processInfo.systemUptime + [read.spec[@"ttlSec"] intValue];
                if (![read.items isEqual:r[@"items"]]) {
                    read.items = r[@"items"];
                    bc_publish(read.target);
                }
            }
        }
        bc_wake();
    };
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0), ^{
        NSString *key = [NSString stringWithFormat:@"plugin:%@:%@",plugin.name,entry];
        if (!query && !read && bc_paused(plugin.root,key)) {
            dispatch_async(dispatch_get_main_queue(), ^{ finish(nil,@"Command disabled. Reload with Cmd+R."); });
            return;
        }
        if (!bc_still_approved(plugin)) {
            dispatch_async(dispatch_get_main_queue(), ^{
                if (!cancelled() && [bc_plugins containsObject:plugin]) {
                    plugin.disabled = YES;
                    [plugin.queue removeAllObjects];
                    for (BCDecoration *d in plugin.decorators) bc_clear(d);
                    if (read) bc_notice(@"background",@"Plugin changed or disabled. Reload with Cmd+R.");
                }
                finish(nil,@"Plugin changed or disabled. Reload with Cmd+R.");
            });
            return;
        }
        bc_run_plugin(plugin.args,plugin.dir,dataDir,input,operation,cancelled,finish);
    });
}

static void bc_schedule(double now) {
    // A replacement may arrive before the cancelled process group has exited.
    BCTransformSession *session = bc_transform;
    if (session.pending && !session.plugin.busy && bc_active < 4) {
        session.pending = NO;
        if (session.plugin.disabled || !bc_still_approved(session.plugin))
            [session fail:@"Plugin changed or disabled. Reload with Cmd+R."];
        else bc_start(session.plugin,session.entry,nil,nil,nil,nil,session,now);
    }
    for (BCPlugin *p in bc_plugins) {
        if (bc_active >= 4) return;
        if (p.busy || p.disabled || !p.queue.count) continue;
        NSDictionary *job = p.queue.firstObject;
        [p.queue removeObjectAtIndex:0];
        BCWindowRequest *window = job[@"window"];
        // Earlier shortcuts may have changed the geometry and advanced the repeat count.
        if (window && bc_capture(window) != 1) {
            bc_notice(@"error",@"The focused window changed");
            continue;
        }
        bc_start(p,job[@"entry"],nil,nil,window,job[@"number"],nil,now);
    }
    for (BCPlugin *p in bc_plugins) {
        if (bc_active >= 3) return;
        if (p.busy || p.disabled) continue;
        for (BCDecoration *d in p.decorators) {
            if (d.target && d.due <= now) {
                bc_start(p,d.spec[@"id"],d,nil,nil,nil,nil,now);
                break;
            }
        }
    }
}

// These values cross the Blood FFI. Keep the numbers stable for invoke_plugin in plugin_host.blood.
typedef NS_ENUM(uint64_t, BCPluginStart) {
    BCStartUnknown = 0,
    BCStartAccepted = 1,
    BCStartHide = 2,
    BCStartAccessDenied = 3,
    BCStartNoWindow = 4,
    BCStartBusy = 5,
    BCStartDisabled = 6,
    BCStartInvalidArgument = 7
};

BCPluginStart bloodcast_plugins_invoke(const uint8_t *key,size_t n) {
    NSArray *parts = [text_of(key,n) componentsSeparatedByString:@"\t"];
    NSString *command = parts.firstObject;
    if (!command.length) return BCStartUnknown;
    if (parts.count > 2) return BCStartInvalidArgument;
    BCPlugin *p = bc_commands[command];
    if (!p) return BCStartUnknown;
    if (p.disabled || bc_paused(p.root,command) || bc_paused(p.root,p.name)) return BCStartDisabled;
    if (p.queue.count >= 4) return BCStartBusy;
    NSString *entry = [command componentsSeparatedByString:@":"].lastObject;
    NSMutableDictionary *job = [@{@"entry":entry} mutableCopy];
    if (parts.count == 2) {
        BOOL accepts = NO;
        for (NSDictionary *cmd in p.manifest[@"commands"])
            if ([cmd[@"id"] isEqual:entry] && cmd[@"numberArgument"]) accepts = YES;
        if (!accepts || !bc_matches(parts[1],@"^[0-9]{1,9}$")) return BCStartInvalidArgument;
        job[@"number"] = @([parts[1] intValue]);
    }
    if (p.manifest[@"textTransform"]) {
        if (bc_transform) return BCStartBusy;
        if (!bc_still_approved(p)) return BCStartDisabled;
        if (![BCTransformSession allowed]) return BCStartAccessDenied;
        bc_transform = [BCTransformSession new];
        BOOL immediate = [[p.approval componentsSeparatedByString:@" "] containsObject:@"--selection"];
        bc_transform.plugin = p;
        bc_transform.entry = entry;
        [bc_transform begin:immediate];
        return BCStartHide;
    }
    if (p.manifest[@"secretClipboard"] && (p.busy || p.queue.count || bc_active >= 4)) return BCStartBusy;
    if (p.reading || (bc_request.plugin == p && bc_request.running)) p.cancelled = YES;
    if (p.manifest[@"window"]) {
        if (!bc_still_approved(p)) return BCStartDisabled;
        BCWindowRequest *window = [BCWindowRequest new];
        window.command = command;
        int captured = bc_capture(window);
        if (captured != 1) return captured == 3 ? BCStartAccessDenied : BCStartNoWindow;
        if (!p.busy && !p.queue.count && bc_active < 4) {
            bc_start(p,entry,nil,nil,window,nil,nil,NSProcessInfo.processInfo.systemUptime);
            return BCStartHide;
        }
        [p.queue addObject:@{@"entry":entry,@"window":window}];
    } else [p.queue addObject:job];
    bc_schedule(NSProcessInfo.processInfo.systemUptime);
    return [p.resultEntries containsObject:entry] ? BCStartAccepted : BCStartHide;
}

static NSString *bc_root;
static NSMutableString *bc_inventory;

uint64_t bloodcast_plugins_inventory(uint8_t *out,size_t cap) {
    if ([bc_inventory lengthOfBytesUsingEncoding:NSUTF8StringEncoding] > cap)
        return put_text(@"!Too many plugins to display",out,cap);
    return put_text(bc_inventory ?: @"",out,cap);
}

uint64_t bloodcast_plugins_switch(const uint8_t *key,size_t n,uint64_t enabled) {
    return bc_root && bc_switch(bc_root,text_of(key,n),enabled != 0);
}

uint64_t bloodcast_plugins_busy(void) {
    if (bc_active || bc_transform || bc_notices.count) return 1;
    for (BCPlugin *p in bc_plugins) if (p.queue.count) return 1;
    return 0;
}

void bloodcast_plugins_stop(void) {
    bc_root = nil;
    bc_inventory = nil;
    bloodcast_transform_clear();
    for (BCPlugin *p in bc_plugins) p.cancelled = YES;
    bc_request = nil;
    bc_last_search = nil;
    bc_plugins = nil;
    bc_commands = nil;
    bc_changes = nil;
    bc_notices = nil;
    bc_visible = nil;
}

uint64_t bloodcast_plugins_load(const uint8_t *home,size_t n,uint8_t *out,size_t cap) {
    bloodcast_plugins_stop();
    NSString *base = text_of(home,n);
    if (![base hasPrefix:@"/"]) return 0;
    NSString *root = [base stringByAppendingPathComponent:@".bloodcast"];
    NSString *packages = [root stringByAppendingPathComponent:@"plugins"];
    if (!bc_dir(packages)) return 0;
    bc_plugins = [NSMutableArray array];
    bc_commands = [NSMutableDictionary dictionary];
    bc_changes = [NSMutableDictionary dictionary];
    bc_notices = [NSMutableArray array];
    NSMutableString *catalog = [NSMutableString string];
    BOOL automatic = NO, queries = NO;
    bc_root = root;
    bc_inventory = [NSMutableString string];
    for (NSDictionary *item in bc_installed(root)) {
        NSString *name = item[@"id"];
        NSString *state = item[@"state"];
        NSString *approval = item[@"approval"];
        NSArray *tokens = item[@"tokens"];
        NSString *dir = item[@"dir"];
        NSDictionary *m = item[@"manifest"];
        [bc_inventory appendFormat:@"package\t%@\t%@\n",name,state];
        NSMutableArray *commands = [NSMutableArray array];
        for (NSDictionary *cmd in m[@"commands"]) {
            NSString *key = [NSString stringWithFormat:@"plugin:%@:%@",name,cmd[@"id"]];
            BOOL enabled = !bc_paused(root,key);
            [bc_inventory appendFormat:@"command\t%@\t%@\t%d\n",key,cmd[@"title"],enabled];
            if (enabled) [commands addObject:cmd];
        }
        if (!approval.length) continue;
        if ([state isEqual:@"paused"]) {
            // Earlier installs used two optional packages to hide individual binding hints.
            if (!m[@"run"]) for (NSDictionary *entry in m[@"decorators"]) {
                if (![tokens containsObject:entry[@"id"]]) continue;
                NSString *row = [NSString stringWithFormat:@"@hidden\t%@\n",entry[@"source"]];
                if ([catalog lengthOfBytesUsingEncoding:NSUTF8StringEncoding]+row.length <= cap)
                    [catalog appendString:row];
            }
            continue;
        }
        if (m[@"commands"]) {
            NSMutableDictionary *filtered = [m mutableCopy];
            filtered[@"commands"] = commands;
            m = filtered;
        }
        if (![state isEqual:@"enabled"]) {
            if ([catalog lengthOfBytesUsingEncoding:NSUTF8StringEncoding]+128 <= cap)
                [catalog appendFormat:@"!Review changed or invalid plugin %@\n",name];
            continue;
        }
        if (m[@"textTransform"] && ![tokens containsObject:@"--text"] && ![tokens containsObject:@"--selection"]) {
            if ([catalog lengthOfBytesUsingEncoding:NSUTF8StringEncoding]+128 <= cap)
                [catalog appendFormat:@"!Approve text access for %@\n",name];
            continue;
        }
        if (m[@"secretClipboard"] && ![tokens containsObject:@"--secret"]) {
            if ([catalog lengthOfBytesUsingEncoding:NSUTF8StringEncoding]+128 <= cap)
                [catalog appendFormat:@"!Approve secret clipboard access for %@\n",name];
            continue;
        }
        if (m[@"window"] && ![tokens containsObject:@"--window"]) {
            if ([catalog lengthOfBytesUsingEncoding:NSUTF8StringEncoding]+128 <= cap)
                [catalog appendFormat:@"!Approve window access for %@\n",name];
            continue;
        }
        NSMutableString *rows = [NSMutableString string];
        NSString *bundle = m[@"iconBundle"];
        NSString *icon = bundle ? bc_icon_path(bundle) : nil;
        BOOL available = bc_label(icon,4096) && [NSFileManager.defaultManager fileExistsAtPath:icon];
        for (NSDictionary *c in m[@"commands"]) {
            [rows appendFormat:@"plugin:%@:%@\t%@\t%d",name,c[@"id"],c[@"title"],[c[@"confirm"] boolValue]];
            if (m[@"window"]) [rows appendString:@"\t@window"];
            else if (available) [rows appendFormat:@"\t%@",icon];
            [rows appendString:@"\n"];
            if (c[@"numberArgument"]) [rows appendFormat:@"@number\tplugin:%@:%@\n",name,c[@"id"]];
        }
        if ([catalog lengthOfBytesUsingEncoding:NSUTF8StringEncoding]+[rows lengthOfBytesUsingEncoding:NSUTF8StringEncoding]+64 > cap) {
            if ([catalog lengthOfBytesUsingEncoding:NSUTF8StringEncoding]+48 <= cap) [catalog appendString:@"!Plugin catalogue is full\n"];
            break;
        }
        [catalog appendString:rows];
        if (!m[@"run"]) continue;
        BCPlugin *p = [BCPlugin new];
        p.root = root;
        p.dir = dir;
        p.name = name;
        p.args = m[@"run"];
        p.approval = approval;
        p.manifest = m;
        p.queue = [NSMutableArray array];
        NSMutableArray *decorators = [NSMutableArray array];
        NSArray *ordered = [m[@"decorators"] sortedArrayUsingDescriptors:@[[NSSortDescriptor sortDescriptorWithKey:@"id" ascending:YES]]];
        for (NSDictionary *spec in ordered) {
            if (![tokens containsObject:spec[@"id"]]) continue;
            BCDecoration *d = [BCDecoration new];
            d.spec = spec;
            [decorators addObject:d];
            automatic = YES;
        }
        p.decorators = decorators;
        NSMutableArray *handlers = [NSMutableArray array];
        for (NSDictionary *spec in m[@"queries"]) {
            if ([tokens containsObject:spec[@"id"]]) [handlers addObject:spec];
        }
        if (handlers.count) {
            queries = YES;
            p.queries = handlers;
            p.source = m[@"source"];
            if (m[@"currencies"]) p.currencies = [NSSet setWithArray:m[@"currencies"]];
        }
        [bc_plugins addObject:p];
        NSMutableSet *results = [NSMutableSet set];
        for (NSDictionary *c in m[@"commands"]) {
            if ([c[@"presentation"] isEqual:@"result"]) [results addObject:c[@"id"]];
            bc_commands[[NSString stringWithFormat:@"plugin:%@:%@",name,c[@"id"]]] = p;
        }
        p.resultEntries = results;
    }
    if (automatic) [catalog appendString:@"@decorators\n"];
    if (queries) [catalog appendString:@"@queries\n"];
    return put_text(catalog,out,cap);
}

uint64_t bloodcast_plugins_poll(const uint8_t *paths,size_t n,uint8_t *out,size_t cap) {
    if (!bc_plugins.count) return 0;
    double now = NSProcessInfo.processInfo.systemUptime;
    NSString *visible = n ? text_of(paths,n) : @"";
    BOOL check = ![visible isEqual:bc_visible] || (n && now >= bc_check_at);
    NSArray *files = nil;
    if (check) {
        bc_visible = visible;
        bc_check_at = now + 1;
        if (n) files = [visible componentsSeparatedByString:@"\n"];
    }
    for (BCPlugin *p in bc_plugins) {
        if (p.disabled) continue;
        for (BCDecoration *d in p.decorators) {
            if (d.items && now >= d.expires) bc_clear(d);
            if (!check) continue;
            NSString *target = bc_running(d.spec[@"bundle"],files);
            if (target && !bc_label(target,4096)) target = nil;
            if (target == d.target || [target isEqual:d.target]) continue;
            if (p.reading == d) p.cancelled = YES;
            bc_clear(d);
            d.target = target;
            d.due = 0;
        }
    }
    bc_schedule(now);
    if (bc_transform.event) {
        NSString *next = bc_transform.event;
        bc_transform.event = nil;
        return put_text(next,out,cap);
    }
    NSString *event = bc_notices.firstObject;
    if (event) [bc_notices removeObjectAtIndex:0];
    else if (bc_changes.count) {
        NSString *key = bc_changes.allKeys.firstObject;
        event = bc_changes[key];
        [bc_changes removeObjectForKey:key];
    }
    if (bc_changes.count || bc_notices.count) bc_wake();
    return event ? put_text(event,out,cap) : 0;
}

uint64_t bloodcast_plugins_query(const uint8_t *text,size_t n,uint8_t *out,size_t cap) {
    NSString *search = n ? text_of(text,n) : nil;
    double now = NSProcessInfo.processInfo.systemUptime;
    if (search != bc_last_search && ![search isEqual:bc_last_search]) {
        if (bc_request.running) bc_request.plugin.cancelled = YES;
        bc_last_search = search;
        bc_request = search ? bc_match_query(search,now) : nil;
    }
    if (!bc_request) return 0;
    BCPlugin *plugin = bc_request.plugin;
    if (plugin.disabled) bc_request.event = @"error\tPlugin changed or disabled. Reload with Cmd+R.\n";
    if (bc_request.event) {
        uint64_t size = put_text(bc_request.event,out,cap);
        bc_request = nil;
        return size ?: put_text(@"error\tPlugin results too large\n",out,cap);
    }
    if (now >= bc_request.due && !plugin.busy && !plugin.queue.count && bc_active < 3)
        bc_start(plugin,bc_request.entry,nil,bc_request,nil,nil,nil,now);
    return 1;
}
