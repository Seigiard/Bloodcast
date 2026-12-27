#pragma once
#import <Foundation/Foundation.h>
#import <CoreGraphics/CGGeometry.h>

@interface BCWindowRequest : NSObject
@property NSString *command;
@property CGRect area;
@property NSUInteger repeat;
@end

@interface BCSelection : NSObject
@property (readonly) BOOL replaceable;
@property NSString *text;
@end

typedef struct {
    BOOL restore;
    CGRect frame;
    NSUInteger anchor;
} BCWindowAction;

int bc_capture(BCWindowRequest *request);
NSString *bc_apply_window(BCWindowRequest *request, BCWindowAction action);
BCSelection *bc_selection(pid_t pid);
BOOL bc_replace_selection(BCSelection *source, NSString *text);
NSInteger bc_board_stamp(void);
BOOL bc_store_secret(NSInteger stamp, NSString *value, int seconds);
NSString *bc_running(NSString *bundle, NSArray *visible);
NSString *bc_icon_path(NSString *bundle);
pid_t bc_source_pid(void);
pid_t bc_front_pid(void);
BOOL bc_selection_allowed(void);
void bc_wake(void);
