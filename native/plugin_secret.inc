// Retain only the ownership stamp. A later copy, even of identical text, belongs to the user.
static NSInteger bc_secret_stamp = -1;
static NSPasteboard *bc_secret_board;

static void bc_clear_secret(NSInteger stamp) {
    if (stamp < 0 || stamp != bc_secret_stamp) return;
    if (bc_secret_board.changeCount == stamp) [bc_secret_board clearContents];
    bc_secret_stamp = -1;
    bc_secret_board = nil;
}

void bloodcast_clear_secret(void) {
    bc_clear_secret(bc_secret_stamp);
}

static BOOL bc_copy_secret(NSPasteboard *board, NSInteger expected, NSString *value, int seconds) {
    NSPasteboardItem *item = [NSPasteboardItem new];
    if (![item setString:@"" forType:@"org.nspasteboard.ConcealedType"] ||
        ![item setString:@"" forType:@"org.nspasteboard.TransientType"] ||
        ![item setString:value forType:NSPasteboardTypeString] || board.changeCount != expected) return NO;
    [board prepareForNewContentsWithOptions:NSPasteboardContentsCurrentHostOnly];
    if (![board writeObjects:@[item]]) return NO;
    NSInteger stamp = board.changeCount;
    bc_secret_board = board;
    bc_secret_stamp = stamp;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        [NSNotificationCenter.defaultCenter addObserverForName:NSApplicationWillTerminateNotification
            object:nil queue:nil usingBlock:^(NSNotification *note) { bloodcast_clear_secret(); }];
    });
    dispatch_after(dispatch_walltime(NULL,(int64_t)seconds * NSEC_PER_SEC),dispatch_get_main_queue(),^{
        bc_clear_secret(stamp);
    });
    return YES;
}
