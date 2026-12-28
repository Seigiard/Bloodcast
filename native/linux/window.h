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
    // Shows the pointer as the one for text, or as the arrow again.
    void (*point)(Window *w, bool text);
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

    ImeCursor ime;      // the place to write in, which `ime_told` is once Blood said
    bool ime_told;
    char preedit[1024]; // what an input method has not decided on yet
    char *commits[16];  // what it has, one for each event that waits
    uint32_t commit_count;

    struct Thing *things; // what is in it (access.h)
    size_t thing_count;
    uint64_t chosen; // the one of them that has the keyboard
    float over_x, over_y; // where the pointer is on it
    bool over, over_text;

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
void bloodcast_x_announce(const char *id, uint32_t ms);
// A window that is never shown, for the clipboard.
xcb_window_t bloodcast_x_helper(void);
// Tells the window manager something about `window`.
void bloodcast_x_tell(xcb_window_t window, const char *type, uint32_t a, uint32_t b, uint32_t c);
// Whether the window manager knows `name`, one of `_NET_SUPPORTED`.
bool bloodcast_x_supports(const char *name);
bool bloodcast_x_dismissed(void);
// Takes the keyboard from the palette, which closes it.
void bloodcast_dismiss(Window *w);
// The display with the pointer, its scale, and what a window there is made of. Whether that can be see-through.
bool bloodcast_x_place(float *scale, xcb_rectangle_t *on, xcb_visualid_t *visual, uint8_t *depth);
Keyboard *bloodcast_x_keyboard(void);
// A pointer as the desktop has it (pointer.c). The arrow is there without asking, except on GNOME.
typedef enum { POINTER_TEXT, POINTER_CROSS, POINTER_ARROW } Pointer;
xcb_cursor_t bloodcast_x_pointer(Pointer which);
void bloodcast_x_pointers_changed(void);
// How much larger than usual the user wants everything there.
float bloodcast_x_scale(void);
// One of the X resources, such as "Xft.dpi", to free, or NULL.
char *bloodcast_x_resource(const char *key);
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
// Adds where the display is that `w` opened on.
void bloodcast_wl_origin(const Window *w, float *x, float *y);
// How many of the desktop's points one of ours is there.
float bloodcast_wl_shrink(const Window *w);

// --- Other apps (target.c)

// Whether the window the palette was opened over has the keyboard again, and giving it back.
bool bloodcast_target_in_front(void);
void bloodcast_to_target(void);
bool bloodcast_target_is_terminal(void);
bool bloodcast_close_windows_of(int64_t pid);
bool bloodcast_target_is_old_terminal(void);
bool bloodcast_target_unknown(void);
char *bloodcast_gnome_front(void);
void bloodcast_gnome_make_way(void);
void bloodcast_gnome_apps(void (*done)(char *paths));
int bloodcast_bus_process(const char *desktop_file);
bool bloodcast_gnome_quit(const char *desktop_file, const int *ids, size_t count);
size_t bloodcast_processes_of(const char *path, int *ids, size_t most);
bool bloodcast_own_primary(void);
int64_t bloodcast_target(void);
uint64_t bloodcast_can_paste(void);
// Whether one of our windows has the keyboard.
bool bloodcast_any_focus(void);
// Whether a Wayland desktop tells which windows there are. It may have none.
bool bloodcast_tops_told(void);
// The path of the desktop file for what a window calls itself, for as long as the next call, or NULL.
const char *bloodcast_app_of(const char *name);
const char *bloodcast_app_with_id(const char *id);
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

// --- What is in our windows (access.c)

// The pointer is on `w` at that point, or no longer. It is another one over text that can be written in.
void bloodcast_over(Window *w, bool on, float x, float y);
void bloodcast_access_free(Window *w);

// --- The screen reader (reader.c)

// Finds out whether there is one, and listens for when there is.
void bloodcast_reader_find(void);
// A window came or went, or has the keyboard now.
void bloodcast_reader_windows(void);
// The place to write in moved.
void bloodcast_reader_caret(Window *w);
// What we are called on the bus of the screen readers, or NULL.
const char *bloodcast_reader_name(void);

// --- The clipboard (clipboard.c)

// Copies the text that is selected in any app. Returns its byte count, or less than 1.
int64_t bloodcast_selected_text(uint8_t *out, size_t cap);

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
char *bloodcast_front_token_for(const char *app, uint32_t ms);
void bloodcast_add_token(DBusMessageIter *call, const char *token);
char *bloodcast_uri_of(const char *path);
// The path of a file:// address, `len` bytes long, to free. NULL for any other.
char *bloodcast_path_of(const char *uri, size_t len);

// All windows that are open; NULL ends the list.
Window **bloodcast_windows(void);
void bloodcast_push(Window *w, HostEvent ev);
// What an input method makes of the keys, with the part of it that is being chosen, in bytes. Empty for nothing more.
void bloodcast_compose(Window *w, const char *text, int32_t from, int32_t to);
void bloodcast_commit(Window *w, const char *text);
void bloodcast_push_point(Window *w, uint32_t kind, uint32_t mods, float x, float y);
void bloodcast_push_wheel(Window *w, uint32_t mods, float dx, float dy);
void bloodcast_set_focus(Window *w, bool on);
// How much smaller a window has to be drawn to fit into this many of the desktop's points.
float bloodcast_shrink(const Window *w, float room_w, float room_h, bool shadow_too);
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
// A key as it was when it was pressed.
typedef struct {
    uint32_t code, sym, text, letter, mods;
    uint32_t held; // the modifiers as X counts them
    int32_t named;
    bool repeat, up;
} Press;
// Has the key do what it does in our windows, unless an input method wants it. `code` is one of X, which are those of
// the kernel and 8 more.
void bloodcast_key_down(Window *w, Keyboard *k, uint32_t code, bool repeat);
void bloodcast_key_up(Window *w, Keyboard *k, uint32_t code);
void bloodcast_press(Window *w, Keyboard *k, const Press *p);
// Tells Blood what the key means.
void bloodcast_pressed(Window *w, Keyboard *k, const Press *p);
// One for `sym`, whatever is on that key.
Press bloodcast_press_for(uint32_t code, uint32_t sym, uint32_t held);
bool bloodcast_key_repeats(const Keyboard *k, uint32_t code);
// The key that `letter` is on, on an American keyboard, or 0.
uint32_t bloodcast_american_key(uint32_t letter);

// --- Input methods (method.c)

// Finds out which way to one there is. Called before a window opens.
void bloodcast_method_find(void);
// Whether an input method may want this key. If so it is out of the caller's hands.
bool bloodcast_method_takes(Window *w, Keyboard *k, const Press *p);
// Whether a key that was pressed still waits for it.
bool bloodcast_method_busy(void);
// Whether it takes what is typed in the window right now, and may show a list of its own for that.
bool bloodcast_method_writes(const Window *w);
// The place to write in moved, came or went, or the keyboard did.
void bloodcast_method_moved(void);
void bloodcast_method_gone(Window *w);
