// A window of Bloodcast's, and what draws the line between window.c and the two ways to have one: x11.c, wayland.c.
#pragma once
#include "host.h"
#include "blood.h"
#include "gpu.h"

// The room around a window for its shadow, in points.
#define SHADOW_PT 40.0f

typedef struct Window Window;

struct xkb_state;
struct xkb_context;
struct xkb_keymap;
typedef struct Keyboard {
    struct xkb_context *context;
    struct xkb_keymap *map;
    struct xkb_state *state;
    void *compose;
    bool composing;
} Keyboard;

typedef struct {
    // Makes the window without showing it.
    bool (*open)(Window *w);
    void (*close)(Window *w);
    // Shows it with the keyboard, or once more takes the keyboard.
    void (*show)(Window *w);
    void (*hide)(Window *w);
    // `w_pt`, `h_pt`, `title` or the place are new.
    void (*resize)(Window *w);
    void (*rename)(Window *w);
    void (*move)(Window *w);
    // Whether it can take a frame. One that comes too early is asked for again.
    bool (*ready)(Window *w);
    // Called around every frame that is shown.
    void (*before_frame)(Window *w);
    void (*after_frame)(Window *w);
    // The display a window would open on, with the y axis pointing down.
    bool (*display)(Window *w, bool at_pointer, DisplayMetrics *out);
    // Lets the pointer, which is down on it, move it.
    void (*drag)(Window *w);
} Backend;

struct Window {
    uint64_t handle;
    const Backend *with; // NULL for one that is only drawn to memory
    uint64_t kind;
    char *title;
    float w_pt, h_pt, min_w, min_h;
    float scale;
    float margin_pt;
    float x, y; // where its frame is in points, the y axis pointing down
    bool placed;
    bool visible;
    bool focused;

    BloodcastSurface on; // what it is drawn to; the backend names the window in `open`
    BloodcastGpu *gpu;
    bool gpu_failed;
    BloodcastLook look;

    HostEvent events[256];
    uint32_t head, tail;
    bool active;       // Blood wants a tick for each frame
    bool tick_waits;   // one is on its way
    unsigned tick_timer;
    uint64_t frames;
    bool missed;       // a frame came while it could not be shown

    ImeCursor ime;
    char preedit[1024], commit[1024];

    void *own; // the backend's
};

extern const Backend bloodcast_x11, bloodcast_wayland;

// --- X11, for more than windows (x11.c)

// Gets the events that no window of ours takes, until one returns true.
void bloodcast_x_listen(bool (*heard)(xcb_generic_event_t *));
// Deals with an event that somebody took out of the queue while waiting for another.
void bloodcast_x_event(xcb_generic_event_t *ev);
// The server's time, which it wants for anything that takes the keyboard.
xcb_timestamp_t bloodcast_x_time(void);
// A window that is never shown, for the clipboard.
xcb_window_t bloodcast_x_helper(void);
// Tells the window manager something about `window`.
void bloodcast_x_tell(xcb_window_t window, const char *type, uint32_t a, uint32_t b, uint32_t c);
// Whether the window manager knows `name`, one of `_NET_SUPPORTED`.
bool bloodcast_x_supports(const char *name);
Keyboard *bloodcast_x_keyboard(void);
// What the desktop's settings daemon tells X apps, such as "Net/ThemeName", to free, or NULL.
char *bloodcast_x_setting(const char *key);

// --- Wayland, for more than windows (wayland.c)

struct wl_seat;
bool bloodcast_wl_places(void);
struct wl_seat *bloodcast_wl_seat(void);
// Another window came to the front, or was clicked, on a desktop that does not take the keyboard from the palette for it.
void bloodcast_other_in_front(void);
// The number of the last key or click, which Wayland wants for much of what a program does.
uint32_t bloodcast_wl_serial(void);
Keyboard *bloodcast_wl_keyboard(void);
// The surface that has the keyboard, or NULL.
struct wl_surface *bloodcast_wl_surface(void);

// --- Other apps (target.c)

// Whether the window the palette was opened over has the keyboard again, and giving it back.
bool bloodcast_target_in_front(void);
void bloodcast_to_target(void);
bool bloodcast_target_is_terminal(void);
int64_t bloodcast_target(void);
// Whether one of our windows has the keyboard.
bool bloodcast_any_focus(void);
// Whether a Wayland desktop tells which windows there are. It may have none.
bool bloodcast_tops_told(void);
// The path of the desktop file for what a window calls itself, for as long as the next call, or NULL.
const char *bloodcast_app_of(const char *name);
// Brings our settings window to the front on Wayland, where that is up to the desktop.
void bloodcast_own_to_front(void);
// Listens no more for what other windows do.
void bloodcast_tops_close(void);

// --- The settings window (forms.c)

// The pointer went down in it.
void bloodcast_pressed_in(Window *w);
// Takes a key while a shortcut is recorded, `key` being 0 for one that can't be part of it.
bool bloodcast_recorded(uint32_t mods, int32_t key);
void bloodcast_record_ends(void);

// --- Pasting (paste.c)

// How many pastes have not been made yet.
uint64_t bloodcast_pasting(void);
// Finds out how it can be done here.
void bloodcast_paste_find(void);

// --- Starting things (launch.c)

// Whether a command has not ended yet.
bool bloodcast_runs_under_way(void);
void bloodcast_adopt(void);
char *bloodcast_front_token(const char *app);
char *bloodcast_uri_of(const char *path);

// All windows that are open; NULL ends the list.
Window **bloodcast_windows(void);
void bloodcast_push(Window *w, HostEvent ev);
void bloodcast_push_point(Window *w, uint32_t kind, uint32_t mods, float x, float y);
void bloodcast_push_wheel(Window *w, uint32_t mods, float dx, float dy);
void bloodcast_set_focus(Window *w, bool on);
// It has another size or scale now.
void bloodcast_window_sized(Window *w, float w_pt, float h_pt, float scale);
// Has Blood draw it again, though nothing in it changed.
void bloodcast_draw_again(Window *w);
// Sends a tick now, or in `ms`.
void bloodcast_tick(Window *w);
void bloodcast_tick_in(Window *w, uint32_t ms);

// --- The keyboard, the same for both (keys.c)

// Takes over `map` and `state`.
void bloodcast_keyboard_set(Keyboard *k, struct xkb_keymap *map, struct xkb_state *state);
uint32_t bloodcast_keyboard_mods(const Keyboard *k);
// What a key that went down means to Blood. `code` is one of X, which are those of the kernel and 8 more.
void bloodcast_key_down(Window *w, Keyboard *k, uint32_t code, bool repeat);
bool bloodcast_key_repeats(const Keyboard *k, uint32_t code);
