#import "mac/bloodcast_mac.m"
#include <assert.h>

int main(void) {
    @autoreleasepool {
        // #given
        CGRect area = CGRectMake(-1440,24,1440,850);
        CGRect right = CGRectMake(-480,24,480,850);
        CGRect center = CGRectMake(-960,24,480,850);
        CGSize minimum = CGSizeMake(720,850);

        // #when
        CGPoint edge = bc_position(right,minimum,area,2);
        CGPoint middle = bc_position(center,minimum,area,1);

        // #then
        assert(CGPointEqualToPoint(edge,CGPointMake(-720,24)));
        assert(CGPointEqualToPoint(middle,CGPointMake(-1080,24)));
        assert(CGRectEqualToRect(bc_screen_rect(NSMakeRect(-1440,26,1440,850),900),area));
        assert(CGRectEqualToRect(bc_screen_rect(NSMakeRect(0,900,1440,880),900),CGRectMake(0,-880,1440,880)));
        assert(bc_overlap(area,CGRectMake(-100,30,300,100)) == 10000);

        // #given
        NSObject *first = [NSObject new], *second = [NSObject new];
        CGRect start = CGRectMake(-1250,90,820,640);
        bc_remember(first,start,right,area);
        bc_remember(second,center,right,area);

        // #when
        bc_remember(first,right,area,area);

        // #then
        assert(CGRectEqualToRect(bc_history(first,area,area).original,start));
        assert(CGRectEqualToRect(bc_history(second,right,area).original,center));
        assert(bc_history(first,CGRectOffset(area,2,0),area));
        assert(!bc_history(first,CGRectOffset(area,3,0),area));
        assert(!bc_history(first,area,CGRectOffset(area,1440,0)));
        assert(!bc_history([NSObject new],area,area));
        bc_remember(first,center,right,area);
        assert(CGRectEqualToRect(bc_history(first,right,area).original,center));
        puts("Window bounds and restore history passed");
    }
}
