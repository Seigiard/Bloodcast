@interface BCTransformSession : NSObject
@property pid_t target;
@property BCSelection *source;
@property NSString *event, *result;
@property BCPlugin *plugin;
@property NSString *entry;
@property BOOL canSend, pending;
@property (atomic) BOOL cancelled;
@end

static BCTransformSession *bc_transform;

void bloodcast_transform_clear(void) {
    bc_transform.cancelled = YES;
    bc_transform.source = nil;
    bc_transform = nil;
}

uint64_t bloodcast_transform_replace(void) {
    BCTransformSession *session = bc_transform;
    if (!session.result || !bc_replace_selection(session.source,session.result)) return 0;
    bloodcast_transform_clear();
    return 1;
}

void bloodcast_transform_send(void) {
    BCTransformSession *session = bc_transform;
    if (!session.canSend) return;
    session.canSend = NO;
    session.pending = YES;
    session.event = @"working\t";
    bc_wake();
}

@implementation BCTransformSession
+ (BOOL)allowed { return bc_selection_allowed(); }
- (BCSelection *)readSelection { return bc_selection(self.target); }

- (void)fail:(NSString *)message {
    self.event = [@"failed\t" stringByAppendingString:message];
    self.source = nil;
    self.canSend = NO;
    bc_wake();
}

- (void)capture:(BOOL)immediate tries:(int)tries {
    if (bc_transform != self) return;
    pid_t front = bc_front_pid();
    if (front != self.target && (front == getpid() || !front) && tries > 0) {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,25*NSEC_PER_MSEC),dispatch_get_main_queue(), ^{
            [self capture:immediate tries:tries-1];
        });
        return;
    }
    if (front != self.target || self.target <= 0 || self.target != bc_source_pid()) {
        [self fail:@"Return to the source app and select text."];
        return;
    }
    self.source = [self readSelection];
    NSString *text = self.source.text;
    if (![text stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet].length) {
        [self fail:@"No readable selection. Select text first."];
    } else if ([NSJSONSerialization dataWithJSONObject:@[text] options:0 error:nil].length > 16000) {
        [self fail:@"Shorten the selection to under 16 KB."];
    } else {
        self.canSend = YES;
        if (immediate) {
            bloodcast_transform_send();
            return;
        }
        self.event = [@"review\t" stringByAppendingString:text];
        bc_wake();
    }
}

- (void)begin:(BOOL)immediate {
    self.target = bc_source_pid();
    dispatch_async(dispatch_get_main_queue(), ^{ [self capture:immediate tries:20]; });
}

- (void)finish:(NSString *)text error:(NSString *)error {
    if (bc_transform != self) return;
    if (error) { [self fail:error]; return; }
    self.result = text;
    NSString *kind = self.source.replaceable ? @"replace\t" : @"result\t";
    self.event = [kind stringByAppendingString:self.result];
}
@end
