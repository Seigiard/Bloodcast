// What Blood's `ui.WindowHost` hands over besides frames, and the numbers it uses. From pkg/ui/ui_host_abi.h of
// Blood 0.0.23, which is under the MIT license.
#pragma once
#include "frame.h"

typedef struct {
    uint32_t kind;
    uint32_t mods;
    int32_t  a;
    int32_t  b;
    uint64_t t_ns;
} HostEvent;
_Static_assert(sizeof(HostEvent) == 24, "HostEvent");

typedef struct {
    F4 frame;       // x, y, w, h in points
    F4 visible;     // without panels and docks
    F4 safe_insets;
    float aux_top_left_w;
    float aux_top_right_w;
    float scale;
    uint32_t flags;
} DisplayMetrics;
_Static_assert(sizeof(DisplayMetrics) == 64, "DisplayMetrics");
#define DISPLAY_IS_PRIMARY 2u
#define DISPLAY_TOP_LEFT_ORIGIN 4u

typedef struct {
    float x, y, w, h;
    uint32_t sel_start, sel_end, active, pad;
} ImeCursor;

typedef struct {
    float glass_opacity, frost_opacity, tint_alpha, corner_radius;
    uint32_t tint_rgb, style, appearance;
} GlassKnobs;
_Static_assert(sizeof(GlassKnobs) == 28, "GlassKnobs");

typedef struct IconRun IconRun;
typedef struct A11yNode A11yNode;
typedef uint64_t (*LiveEventFn)(uint64_t host, const HostEvent *ev, uint64_t ctx);

enum {
    EV_TICK = 1, EV_RESIZE, EV_MOVE, EV_DOWN, EV_UP, EV_SCROLL, EV_KEY, EV_TEXT, EV_MENU, EV_QUIT, EV_HOTKEY,
    EV_BLUR, EV_FOCUS, EV_MODS, EV_PREEDIT, EV_COMMIT, EV_A11Y_ACTION, EV_KEY_UP, EV_REOPEN,
};

// Blood names the keys as a Mac does: Ctrl is its Cmd, and the key with the logo its Control.
enum { MOD_CTRL = 1, MOD_SHIFT = 2, MOD_ALT = 4, MOD_SUPER = 8, MOD_REPEAT = 16 };
#define BUTTON_RIGHT (1u << 16)
#define BUTTON_MIDDLE (2u << 16)

#define WHEEL_BEGAN (2u << 16)
#define WHEEL_CHANGED (3u << 16)
#define WHEEL_ENDED (5u << 16)
#define WHEEL_PRECISE (1u << 22)

enum {
    KEY_TAB = 9, KEY_ENTER = 13, KEY_ESCAPE = 27, KEY_SPACE = 32, KEY_BACKSPACE = 127,
    KEY_UP = 0xF700, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_F1,
    KEY_INSERT = 0xF727, KEY_DELETE, KEY_HOME, KEY_END = 0xF72B, KEY_PAGE_UP, KEY_PAGE_DOWN,
};

enum { CURSOR_DEFAULT, CURSOR_POINTER, CURSOR_TEXT, CURSOR_RESIZE_EW, CURSOR_RESIZE_NS };

// blood_ui_open's kind
#define WINDOW_KIND_MASK 0x7Fu
#define WINDOW_PANEL 1u
#define WINDOW_START_HIDDEN 0x80u
#define WINDOW_HEADLESS 0x100u
#define WINDOW_SCALE_1X 0x2000u
#define WINDOW_LIGHT 0x4000u

// blood_ui_present_frame's flags
#define PRESENT_ACTIVE 1u
#define PRESENT_OFFSCREEN 8u

// blood_ui_capabilities
#define CAP_TRIS (1ull << 0)
#define CAP_GLASS (1ull << 2)
#define CAP_HOTKEYS (1ull << 4)
#define CAP_PANEL_ORIGIN (1ull << 8)
#define CAP_LAYER_OVERLAY (1ull << 9)
#define CAP_HIDE_TO_APP (1ull << 12)
#define CAP_A11Y (1ull << 13)
#define CAP_IME (1ull << 14)
