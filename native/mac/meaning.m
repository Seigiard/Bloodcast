// What the dictionaries that are switched on in the Dictionary app say about a word, see meaning.blood.
#import "shared.h"
#import <CoreServices/CoreServices.h>

static NSString *g_word, *g_said;
static bool g_asking;

// Writes what they say as they print it. Finding it takes a moment, the first time most of all, so it is done off the main
// thread: UINT64_MAX says to ask again once the loop has been woken.
uint64_t bloodcast_meaning(const uint8_t *word, size_t len, uint8_t *out, size_t cap) {
    NSString *text = bloodcast_text_of(word, len);
    if (!text.length) return 0;
    if (g_asking) return UINT64_MAX;
    if ([text isEqual:g_word]) return bloodcast_put_text(g_said, out, cap);
    g_asking = true;
    static dispatch_queue_t one;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ one = dispatch_queue_create("bloodcast.meaning", dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL, QOS_CLASS_USER_INITIATED, 0)); });
    dispatch_async(one, ^{
        NSString *said = CFBridgingRelease(DCSCopyTextDefinition(NULL, (__bridge CFStringRef)text, CFRangeMake(0, (CFIndex)text.length))) ?: @"";
        // Some entries go on for pages. A letter is never cut in two.
        if (said.length > 8000) said = [said substringToIndex:[said rangeOfComposedCharacterSequenceAtIndex:8000].location];
        dispatch_async(dispatch_get_main_queue(), ^{
            g_word = text;
            g_said = said;
            g_asking = false;
            bloodcast_wake_loop();
        });
    });
    return UINT64_MAX;
}
