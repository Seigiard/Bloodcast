@interface BCSearchRequest : NSObject
@property BCPlugin *plugin;
@property NSString *entry, *event;
@property NSArray *tokens;
@property double due;
@property BOOL running;
@end
@implementation BCSearchRequest
@end

// Each edit replaces the request object, even when the user types A, B, then A again.
static BCSearchRequest *bc_request;
static NSString *bc_last_search;

static NSArray *bc_query_tokens(NSArray *words, NSArray *pattern, NSSet *currencies) {
    BOOL currency = currencies && bc_currency_pattern(pattern);
    if (currency ? (words.count < 2 || words.count > 4) : words.count != pattern.count) return nil;
    NSMutableArray *tokens = [NSMutableArray array];
    for (NSUInteger i = 0; i < words.count; i++) {
        NSString *word = words[i], *part = pattern[i];
        if (word.length > 64) return nil;
        if ([part isEqual:@"<decimal>"]) {
            if (!bc_matches(word,@"^[+-]?[0-9]+([.,][0-9]+)?$")) return nil;
            [tokens addObject:[word stringByReplacingOccurrencesOfString:@"," withString:@"."]];
        } else if ([part isEqual:@"<code3>"]) {
            if (!bc_matches(word,currency && i == 3 ? @"^[a-zA-Z]{1,3}$" : @"^[a-zA-Z]{3}$")) return nil;
            NSString *code = word.uppercaseString;
            if (currency && i == 1 && ![currencies containsObject:code]) return nil;
            [tokens addObject:code];
        } else {
            if (!bc_matches(word,@"^[a-zA-Z]+$") ||
                ![[part componentsSeparatedByString:@"|"] containsObject:word.lowercaseString]) return nil;
            [tokens addObject:word.lowercaseString];
        }
    }
    return tokens;
}

static BCSearchRequest *bc_match_query(NSString *text, double now) {
    NSMutableArray *words = [NSMutableArray array];
    for (NSString *word in [text componentsSeparatedByCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet])
        if (word.length) [words addObject:word];
    if (!bc_list(words,2,8)) return nil;
    BCSearchRequest *request = nil;
    for (BCPlugin *plugin in bc_plugins) {
        if (plugin.disabled) continue;
        for (NSDictionary *spec in plugin.queries) {
            NSArray *tokens = bc_query_tokens(words,spec[@"match"],plugin.currencies);
            if (!tokens) continue;
            if (request) {
                request.event = @"error\tMultiple plugins match this search\n";
                return request;
            }
            request = [BCSearchRequest new];
            request.plugin = plugin;
            request.entry = spec[@"id"];
            request.tokens = tokens;
            request.due = now + 0.120;
        }
    }
    return request;
}

static BOOL bc_query_reply(NSDictionary *r) {
    if (!bc_fields(r,@[@"v",@"id",@"kind",@"items"]) || ![r[@"kind"] isEqual:@"results"]
        || !bc_list(r[@"items"],0,256)) return NO;
    NSMutableSet *ids = [NSMutableSet set];
    for (NSDictionary *item in r[@"items"]) {
        if (!bc_fields(item,@[@"id",@"title",@"note",@"copy"]) || !bc_name(item[@"id"])
            || [ids containsObject:item[@"id"]] || !bc_label(item[@"title"],256)
            || (item[@"note"] && !bc_label(item[@"note"],256)) || !bc_label(item[@"copy"],1024)) return NO;
        [ids addObject:item[@"id"]];
    }
    return YES;
}

static NSString *bc_result_event(NSDictionary *source, NSArray *items) {
    NSMutableString *event = [NSMutableString stringWithString:@"results"];
    if (source) [event appendFormat:@"\t%@\t%@",source[@"title"],source[@"url"]];
    [event appendString:@"\n"];
    for (NSDictionary *row in items)
        [event appendFormat:@"%@\t%@\t%@\n",row[@"title"],row[@"copy"],row[@"note"] ?: @""];
    return event;
}
