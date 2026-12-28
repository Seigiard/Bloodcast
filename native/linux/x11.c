// Windows, keys and the pointer on X11. GNOME's Wayland gives an app no say in where its window goes, so there the
// palette comes through Xwayland and this file too.
#include "window.h"
#include "desktop.h"
#include "hotkeys.h"
#include <dlfcn.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <xcb/randr.h>
#include <xcb/xcb_icccm.h>
#include <unistd.h>
#include <xcb/xfixes.h>
#include <xcb/xinput.h>
#include <xcb/xkb.h>
#include <xkbcommon/xkbcommon-x11.h>

typedef struct {
    xcb_window_t id;
    xcb_colormap_t colors;
    uint32_t depth;
    bool mapped, rounded;
    unsigned insist; // the timer that takes the keyboard when the window manager does not give it
    int asked; // how often it has asked GNOME for it since it was shown
} XWindow;

static xcb_connection_t *x;
static xcb_screen_t *screen;
static xcb_window_t helper;
static xcb_window_t under; // see `watch_clicks`
static bool dismissed;
static Keyboard keyboard;
static uint8_t fixes_event, randr_event, xkb_event, input_opcode;
static uint16_t master_pointer; // the one that pressed last
static int32_t keyboard_id;
static uint32_t held; // the key that is down, to tell a repeat from a press
static bool (*listeners[8])(xcb_generic_event_t *);
static int listener_count;

// --- The server

xcb_window_t bloodcast_x_root(void) { return screen ? screen->root : 0; }
xcb_window_t bloodcast_x_helper(void) { return helper; }
Keyboard *bloodcast_x_keyboard(void) { return &keyboard; }

xcb_atom_t bloodcast_x_atom(const char *name) {
    static struct { char *name; xcb_atom_t atom; } known[96];
    int i = 0;
    for (; i < 96 && known[i].name; i++) if (!strcmp(known[i].name, name)) return known[i].atom;
    xcb_intern_atom_reply_t *got = xcb_intern_atom_reply(x, xcb_intern_atom(x, 0, (uint16_t)strlen(name), name), NULL);
    xcb_atom_t atom = got ? got->atom : XCB_ATOM_NONE;
    free(got);
    if (i < 96) {
        known[i].name = strdup(name);
        known[i].atom = atom;
    }
    return atom;
}

void *bloodcast_x_property(xcb_window_t window, xcb_atom_t property, xcb_atom_t type, size_t *len) {
    if (len) *len = 0;
    if (!x || !window) return NULL;
    Text t = {};
    for (uint32_t at = 0;;) {
        xcb_get_property_reply_t *got = xcb_get_property_reply(x, xcb_get_property(x, 0, window, property, type, at, 65536), NULL);
        if (!got || got->type == XCB_ATOM_NONE) {
            free(got);
            break;
        }
        int n = xcb_get_property_value_length(got);
        bloodcast_add_bytes(&t, xcb_get_property_value(got), (size_t)n);
        uint32_t left = got->bytes_after;
        free(got);
        if (!left || !n) break;
        at += (uint32_t)n / 4;
    }
    if (len) *len = t.len;
    return t.data;
}

static uint32_t number_property(xcb_window_t window, const char *name, xcb_atom_t type) {
    size_t len;
    uint32_t *got = bloodcast_x_property(window, bloodcast_x_atom(name), type, &len);
    uint32_t v = got && len >= 4 ? got[0] : 0;
    free(got);
    return v;
}

bool bloodcast_x_supports(const char *name) {
    size_t len;
    xcb_atom_t *all = bloodcast_x_property(bloodcast_x_root(), bloodcast_x_atom("_NET_SUPPORTED"), XCB_ATOM_ATOM, &len), want = bloodcast_x_atom(name);
    bool found = false;
    for (size_t i = 0; all && i < len / 4; i++) found |= all[i] == want;
    free(all);
    return found;
}

char *bloodcast_x_setting(const char *key) {
    if (!bloodcast_x()) return NULL;
    size_t n = strlen(key);
    char *name = NULL;
    xcb_get_selection_owner_reply_t *who = xcb_get_selection_owner_reply(bloodcast_x(), xcb_get_selection_owner(bloodcast_x(), bloodcast_x_atom("_XSETTINGS_S0")), NULL);
    size_t len = 0;
    xcb_atom_t all = bloodcast_x_atom("_XSETTINGS_SETTINGS");
    uint8_t *list = who && who->owner ? bloodcast_x_property(who->owner, all, all, &len) : NULL;
    // The type, a gap, the name's length, the name, a serial of four bytes, then the value's length and the value.
    uint8_t *at = list ? memmem(list, len, key, n) : NULL;
    if (at) {
        uint8_t *value = at + (n + 3) / 4 * 4 + 4;
        uint32_t size = 0;
        if (value + 4 <= list + len) memcpy(&size, value, 4);
        if (list[0] != 0) size = __builtin_bswap32(size);
        if (size && size < 128 && value + 4 + size <= list + len) name = strndup((char *)value + 4, size);
    }
    free(list);
    free(who);
    return name;
}

static bool managed(void) { return number_property(screen->root, "_NET_SUPPORTING_WM_CHECK", XCB_ATOM_WINDOW) != 0; }

// Whether windows can be see-through: somebody owns the selection that says so.
static bool composited(void) {
    char name[24];
    snprintf(name, sizeof name, "_NET_WM_CM_S%d", 0);
    xcb_get_selection_owner_reply_t *got = xcb_get_selection_owner_reply(x, xcb_get_selection_owner(x, bloodcast_x_atom(name)), NULL);
    bool there = got && got->owner;
    free(got);
    return there;
}

void bloodcast_x_tell(xcb_window_t window, const char *type, uint32_t a, uint32_t b, uint32_t c) {
    xcb_client_message_event_t ev = { .response_type = XCB_CLIENT_MESSAGE, .format = 32, .window = window, .type = bloodcast_x_atom(type), .data.data32 = { a, b, c, 1 } };
    xcb_send_event(x, 0, screen->root, XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY | XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT, (const char *)&ev);
    xcb_flush(x);
}

// One message about the start of an app, as the desktops expect it: cut into pieces, with a zero after the last.
static void tell_of_start(const char *message) {
    size_t len = strlen(message) + 1;
    for (size_t at = 0; at < len; at += 20) {
        xcb_client_message_event_t ev = { .response_type = XCB_CLIENT_MESSAGE, .format = 8, .window = helper, .type = bloodcast_x_atom(at ? "_NET_STARTUP_INFO" : "_NET_STARTUP_INFO_BEGIN") };
        memcpy(ev.data.data8, message + at, len - at < 20 ? len - at : 20);
        xcb_send_event(x, 0, screen->root, XCB_EVENT_MASK_PROPERTY_CHANGE, (const char *)&ev);
    }
    xcb_flush(x);
}

static void start_over(void *id) {
    char *message = bloodcast_format("remove: ID=%s", (char *)id);
    tell_of_start(message);
    free(message);
    free(id);
}

// Tells the desktop that an app gets the word `id`. GNOME lets a running one come to the front only with one it knows,
// and the pointer waits until the app has used it, or for `ms`.
void bloodcast_x_announce(const char *id, uint32_t ms) {
    char *message = bloodcast_format("new: ID=%s NAME=Bloodcast SCREEN=0", id);
    tell_of_start(message);
    free(message);
    bloodcast_after(ms, start_over, strdup(id));
}

static bool process(void);

xcb_timestamp_t bloodcast_x_time(void) {
    // Appending nothing to a property brings an event with the time.
    xcb_change_property(x, XCB_PROP_MODE_APPEND, helper, XCB_ATOM_WM_NAME, XCB_ATOM_STRING, 8, 0, NULL);
    xcb_flush(x);
    static xcb_generic_event_t *kept[64];
    int count = 0;
    xcb_timestamp_t time = XCB_CURRENT_TIME;
    for (xcb_generic_event_t *ev; !time && count < 64 && (ev = xcb_wait_for_event(x));) {
        xcb_property_notify_event_t *got = (void *)ev;
        if ((ev->response_type & 0x7F) == XCB_PROPERTY_NOTIFY && got->window == helper && got->atom == XCB_ATOM_WM_NAME) {
            time = got->time;
            free(ev);
        } else kept[count++] = ev;
    }
    for (int i = 0; i < count; i++) {
        bloodcast_x_event(kept[i]);
        free(kept[i]);
    }
    return time;
}

void bloodcast_x_listen(bool (*heard)(xcb_generic_event_t *)) {
    if (listener_count == 8) abort();
    listeners[listener_count++] = heard;
}

// --- The keyboard

// GNOME, KDE and all that uses Qt come with this half of xkbcommon, and other desktops may not have it.
static struct {
    typeof(&xkb_x11_get_core_keyboard_device_id) keyboard;
    typeof(&xkb_x11_keymap_new_from_device) map;
    typeof(&xkb_x11_state_new_from_device) state;
} asks;

// Without it: the keymap that the server's settings name, and which part of that is in use.
static struct xkb_state *named_keymap(struct xkb_keymap **map) {
    size_t len = 0, n = 0;
    char *all = bloodcast_x_property(screen->root, bloodcast_x_atom("_XKB_RULES_NAMES"), XCB_ATOM_STRING, &len);
    const char *names[5] = {}; // rules, model, layouts, variants, options
    for (const char *at = all; at && at < all + len && n < 5; at += strlen(at) + 1) names[n++] = at;
    *map = xkb_keymap_new_from_names(keyboard.context, &(struct xkb_rule_names){ names[0], names[1], names[2], names[3], names[4] }, XKB_KEYMAP_COMPILE_NO_FLAGS);
    free(all);
    struct xkb_state *state = *map ? xkb_state_new(*map) : NULL;
    xcb_xkb_get_state_reply_t *now = xcb_xkb_get_state_reply(x, xcb_xkb_get_state(x, (xcb_xkb_device_spec_t)keyboard_id), NULL);
    if (state && now) xkb_state_update_mask(state, now->baseMods, now->latchedMods, now->lockedMods, (xkb_layout_index_t)now->baseGroup, (xkb_layout_index_t)now->latchedGroup, now->lockedGroup);
    free(now);
    return state;
}

static void read_keymap(void) {
    if (!keyboard.context) keyboard.context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    struct xkb_keymap *map = asks.state ? asks.map(keyboard.context, x, keyboard_id, XKB_KEYMAP_COMPILE_NO_FLAGS) : NULL;
    struct xkb_state *state = map ? asks.state(map, x, keyboard_id) : asks.state ? NULL : named_keymap(&map);
    if (state) bloodcast_keyboard_set(&keyboard, map, state);
    else xkb_keymap_unref(map);
}

// Programs that type for the user, such as xdotool and what puts in emoji with it, have a letter that is on no key on a
// spare one for a moment. Once a frame is drawn that is over, so a connection of its own looks at once.
typedef struct { xcb_timestamp_t at; xcb_keycode_t key; xcb_keysym_t plain, shifted; } Lent;
static Lent lent[64];
static uint32_t lent_count;
static pthread_mutex_t lent_lock = PTHREAD_MUTEX_INITIALIZER;

static void *watch_spare_keys(void *unused) {
    xcb_connection_t *c = xcb_connect(NULL, NULL);
    const xcb_query_extension_reply_t *there = xcb_connection_has_error(c) ? NULL : xcb_get_extension_data(c, &xcb_xkb_id);
    if (there && there->present) {
        free(xcb_xkb_use_extension_reply(c, xcb_xkb_use_extension(c, 1, 0), NULL));
        xcb_xkb_select_events_details_t none = {};
        xcb_xkb_select_events_aux(c, XCB_XKB_ID_USE_CORE_KBD, XCB_XKB_EVENT_TYPE_MAP_NOTIFY, 0, 0, XCB_XKB_MAP_PART_KEY_SYMS, XCB_XKB_MAP_PART_KEY_SYMS, &none);
        xcb_flush(c);
        for (xcb_generic_event_t *ev; (ev = xcb_wait_for_event(c)); free(ev)) {
            xcb_xkb_map_notify_event_t *m = (void *)ev;
            if ((ev->response_type & 0x7F) != there->first_event || ev->pad0 != XCB_XKB_MAP_NOTIFY || !(m->changed & XCB_XKB_MAP_PART_KEY_SYMS) || m->nKeySyms != 1) continue;
            xcb_get_keyboard_mapping_reply_t *map = xcb_get_keyboard_mapping_reply(c, xcb_get_keyboard_mapping(c, m->firstKeySym, 1), NULL);
            if (!map) continue;
            const xcb_keysym_t *syms = xcb_get_keyboard_mapping_keysyms(map);
            Lent now = { m->time, m->firstKeySym, map->keysyms_per_keycode > 0 ? syms[0] : 0, map->keysyms_per_keycode > 1 ? syms[1] : 0 };
            pthread_mutex_lock(&lent_lock);
            lent[lent_count++ % 64] = now;
            pthread_mutex_unlock(&lent_lock);
            free(map);
        }
    }
    xcb_disconnect(c);
    return unused;
}

static void look_at_spare_keys(void) {
    static bool looks;
    if (looks || !xkb_event) return;
    looks = true;
    pthread_t thread;
    pthread_attr_t little;
    pthread_attr_init(&little);
    pthread_attr_setstacksize(&little, 65536);
    if (!pthread_create(&thread, &little, watch_spare_keys, NULL)) pthread_detach(thread);
    pthread_attr_destroy(&little);
}

// What was on the key when it was pressed, if it was put there just before, or 0.
static xcb_keysym_t lent_to(const xcb_key_press_event_t *k) {
    xcb_keysym_t is = 0;
    pthread_mutex_lock(&lent_lock);
    for (uint32_t back = 1; back <= 64 && back <= lent_count; back++) {
        const Lent *l = &lent[(lent_count - back) % 64];
        int32_t since = (int32_t)(k->time - l->at);
        // In the same moment it was the letter that came first.
        if (l->key != k->detail || since < 0 || (!since && !l->plain)) continue;
        if (since < 1000) is = k->state & XCB_MOD_MASK_SHIFT && l->shifted ? l->shifted : l->plain;
        break;
    }
    pthread_mutex_unlock(&lent_lock);
    return is;
}

static void open_keyboard(void) {
    const xcb_query_extension_reply_t *there = xcb_get_extension_data(x, &xcb_xkb_id);
    xcb_xkb_use_extension_reply_t *use = there && there->present ? xcb_xkb_use_extension_reply(x, xcb_xkb_use_extension(x, 1, 0), NULL) : NULL;
    bool may = use && use->supported;
    free(use);
    if (!may) return;
    xkb_event = there->first_event;
    void *lib = dlopen("libxkbcommon-x11.so.0", RTLD_NOW | RTLD_LOCAL);
    if (lib) {
        asks.keyboard = (typeof(asks.keyboard))dlsym(lib, "xkb_x11_get_core_keyboard_device_id");
        asks.map = (typeof(asks.map))dlsym(lib, "xkb_x11_keymap_new_from_device");
        if (asks.keyboard && asks.map) asks.state = (typeof(asks.state))dlsym(lib, "xkb_x11_state_new_from_device");
    }
    keyboard_id = asks.state ? asks.keyboard(x) : XCB_XKB_ID_USE_CORE_KBD;
    uint16_t events = XCB_XKB_EVENT_TYPE_NEW_KEYBOARD_NOTIFY | XCB_XKB_EVENT_TYPE_MAP_NOTIFY | XCB_XKB_EVENT_TYPE_STATE_NOTIFY;
    uint16_t parts = XCB_XKB_MAP_PART_KEY_TYPES | XCB_XKB_MAP_PART_KEY_SYMS | XCB_XKB_MAP_PART_MODIFIER_MAP | XCB_XKB_MAP_PART_EXPLICIT_COMPONENTS
        | XCB_XKB_MAP_PART_KEY_ACTIONS | XCB_XKB_MAP_PART_VIRTUAL_MODS | XCB_XKB_MAP_PART_VIRTUAL_MOD_MAP;
    uint16_t states = XCB_XKB_STATE_PART_MODIFIER_BASE | XCB_XKB_STATE_PART_MODIFIER_LATCH | XCB_XKB_STATE_PART_MODIFIER_LOCK
        | XCB_XKB_STATE_PART_GROUP_BASE | XCB_XKB_STATE_PART_GROUP_LATCH | XCB_XKB_STATE_PART_GROUP_LOCK;
    xcb_xkb_select_events_details_t details = {
        .affectNewKeyboard = XCB_XKB_NKN_DETAIL_KEYCODES, .newKeyboardDetails = XCB_XKB_NKN_DETAIL_KEYCODES, .affectState = states, .stateDetails = states,
    };
    xcb_xkb_select_events_aux(x, (xcb_xkb_device_spec_t)keyboard_id, events, 0, 0, parts, parts, &details);
    // A key that is held says so by presses alone.
    uint32_t flag = XCB_XKB_PER_CLIENT_FLAG_DETECTABLE_AUTO_REPEAT;
    xcb_xkb_per_client_flags_unchecked(x, (xcb_xkb_device_spec_t)keyboard_id, flag, flag, 0, 0, 0);
    read_keymap();
}

static bool keys_are_old; // what we know of them
static unsigned keys_timer;

static void renew_keys(void) {
    if (keys_are_old) read_keymap();
    keys_are_old = false;
}

static void keys_moved(void *unused) {
    (void)unused;
    keys_timer = 0;
    renew_keys();
    bloodcast_x_keys_moved();
}

static void keyboard_event(xcb_generic_event_t *ev) {
    xcb_xkb_state_notify_event_t *s = (void *)ev;
    if (ev->pad0 == XCB_XKB_STATE_NOTIFY) {
        if (keyboard.state) xkb_state_update_mask(keyboard.state, s->baseMods, s->latchedMods, s->lockedMods, (xkb_layout_index_t)s->baseGroup, (xkb_layout_index_t)s->latchedGroup, s->lockedGroup);
    } else if (ev->pad0 == XCB_XKB_NEW_KEYBOARD_NOTIFY || ev->pad0 == XCB_XKB_MAP_NOTIFY) {
        // Many of these come at once, and reading them all takes a while.
        keys_are_old = true;
        if (!keys_timer) keys_timer = bloodcast_after(100, keys_moved, NULL);
    }
}

// --- The pointer. XInput tells how far a touchpad scrolled; the old way only knows whole notches.

typedef struct { uint16_t device, axis; bool across; double step, last; bool known; } Wheel;
static Wheel wheels[16];
static int wheel_count;

static double real(xcb_input_fp3232_t v) { return v.integral + v.frac / 4294967296.0; }

static void read_wheels(void) {
    wheel_count = 0;
    xcb_input_xi_query_device_reply_t *all = xcb_input_xi_query_device_reply(x, xcb_input_xi_query_device(x, XCB_INPUT_DEVICE_ALL), NULL);
    if (!all) return;
    for (xcb_input_xi_device_info_iterator_t d = xcb_input_xi_query_device_infos_iterator(all); d.rem; xcb_input_xi_device_info_next(&d)) {
        for (xcb_input_device_class_iterator_t c = xcb_input_xi_device_info_classes_iterator(d.data); c.rem; xcb_input_device_class_next(&c)) {
            if (c.data->type != XCB_INPUT_DEVICE_CLASS_TYPE_SCROLL || wheel_count == 16) continue;
            xcb_input_scroll_class_t *s = (void *)c.data;
            wheels[wheel_count++] = (Wheel){ d.data->deviceid, s->number, s->scroll_type == XCB_INPUT_SCROLL_TYPE_HORIZONTAL, real(s->increment), 0, false };
        }
    }
    free(all);
}

static void open_pointer(void) {
    const xcb_query_extension_reply_t *there = xcb_get_extension_data(x, &xcb_input_id);
    if (!there || !there->present) return;
    xcb_input_xi_query_version_reply_t *got = xcb_input_xi_query_version_reply(x, xcb_input_xi_query_version(x, 2, 2), NULL);
    if (got && got->major_version >= 2) input_opcode = there->major_opcode;
    free(got);
    if (input_opcode) read_wheels();
}

static Window *window_with(xcb_window_t id) {
    for (Window **w = bloodcast_windows(); *w; w++) if ((*w)->with == &bloodcast_x11 && ((XWindow *)(*w)->own)->id == id) return *w;
    return NULL;
}

static float inside(const Window *w, double px) { return (float)(px / w->scale) - w->margin_pt; }

static void button(Window *w, bool down, uint32_t which, double px, double py) {
    uint32_t mods = bloodcast_keyboard_mods(&keyboard);
    float px_pt = inside(w, px), py_pt = inside(w, py);
    if (which >= 1 && which <= 3) bloodcast_push_point(w, down ? EV_DOWN : EV_UP, mods | (which == 3 ? BUTTON_RIGHT : which == 2 ? BUTTON_MIDDLE : 0), px_pt, py_pt);
    else if (which >= 4 && which <= 7 && down) {
        bloodcast_push_point(w, EV_MOVE, mods, px_pt, py_pt);
        float by = which == 4 || which == 6 ? 48.0f : -48.0f;
        bloodcast_push_wheel(w, mods, which > 5 ? by : 0, which > 5 ? 0 : by);
    }
}

// Whether the palette lost the keyboard to a click elsewhere, though X11 may still give it the keys.
bool bloodcast_x_dismissed(void) { return dismissed; }
void bloodcast_dismiss(Window *w) {
    dismissed = true;
    bloodcast_set_focus(w, false);
}

// A click that is not on the palette closes it.
static void clicked_somewhere(void) {
    for (Window **w = bloodcast_windows(); *w; w++) {
        XWindow *own = (*w)->own;
        if ((*w)->with != &bloodcast_x11 || ((*w)->kind & WINDOW_KIND_MASK) != WINDOW_PANEL || !own->mapped) continue;
        xcb_query_pointer_reply_t *at = xcb_query_pointer_reply(x, xcb_query_pointer(x, own->id), NULL);
        float left = at ? inside(*w, at->win_x) : 0, top = at ? inside(*w, at->win_y) : 0;
        if (at && (left < 0 || top < 0 || left >= (*w)->w_pt || top >= (*w)->h_pt)) bloodcast_dismiss(*w);
        free(at);
    }
}

static void pointer_event(xcb_generic_event_t *ev) {
    xcb_ge_generic_event_t *ge = (void *)ev;
    if (ge->event_type == XCB_INPUT_DEVICE_CHANGED || ge->event_type == XCB_INPUT_HIERARCHY) {
        read_wheels();
        return;
    }
    if (ge->event_type == XCB_INPUT_ENTER || ge->event_type == XCB_INPUT_LEAVE) {
        xcb_input_enter_event_t *e = (void *)ev;
        Window *w = window_with(e->event);
        // What was scrolled elsewhere is not for us.
        for (int i = 0; i < wheel_count; i++) wheels[i].known = false;
        if (w) bloodcast_over(w, ge->event_type == XCB_INPUT_ENTER, inside(w, e->event_x / 65536.0), inside(w, e->event_y / 65536.0));
        return;
    }
    if (ge->event_type == XCB_INPUT_RAW_BUTTON_PRESS) {
        // The wheel is four of the buttons.
        if (((xcb_input_raw_button_press_event_t *)ev)->detail <= 3) clicked_somewhere();
        return;
    }
    if (ge->event_type != XCB_INPUT_MOTION && ge->event_type != XCB_INPUT_BUTTON_PRESS && ge->event_type != XCB_INPUT_BUTTON_RELEASE) return;
    xcb_input_button_press_event_t *b = (void *)ev; // a motion looks the same
    Window *w = window_with(b->event);
    if (!w) return;
    double px = b->event_x / 65536.0, py = b->event_y / 65536.0;
    if (ge->event_type != XCB_INPUT_MOTION) {
        master_pointer = b->deviceid;
        // The wheel comes as a button too, for those who don't know better.
        if (!(b->flags & XCB_INPUT_POINTER_EVENT_FLAGS_POINTER_EMULATED)) button(w, ge->event_type == XCB_INPUT_BUTTON_PRESS, b->detail, px, py);
        return;
    }
    uint32_t mods = bloodcast_keyboard_mods(&keyboard);
    bloodcast_push_point(w, EV_MOVE, mods, inside(w, px), inside(w, py));
    bloodcast_over(w, true, inside(w, px), inside(w, py));
    const uint32_t *mask = xcb_input_button_press_valuator_mask(b);
    const xcb_input_fp3232_t *value = xcb_input_button_press_axisvalues(b);
    float dx = 0, dy = 0;
    bool whole = true;
    for (uint32_t axis = 0; axis < b->valuators_len * 32u; axis++) {
        if (!(mask[axis / 32] & 1u << axis % 32)) continue;
        double at = real(*value++);
        for (int i = 0; i < wheel_count; i++) {
            Wheel *s = &wheels[i];
            if (s->device != b->sourceid || s->axis != axis || s->step == 0) continue;
            double notches = s->known ? (at - s->last) / s->step : 0;
            s->last = at;
            s->known = true;
            if (fabs(notches) > 20) continue; // It was set to something else, not scrolled.
            whole &= notches == round(notches);
            if (s->across) dx -= (float)notches * 48.0f;
            else dy -= (float)notches * 48.0f;
        }
    }
    if (dx != 0 || dy != 0) bloodcast_push_wheel(w, mods | (whole ? 0 : WHEEL_PRECISE), dx, dy);
}

// --- Displays

char *bloodcast_x_resource(const char *key) {
    char *all = bloodcast_x_property(bloodcast_x_root(), XCB_ATOM_RESOURCE_MANAGER, XCB_ATOM_STRING, NULL), *found = NULL;
    size_t n = strlen(key);
    for (char *line = all; line && !found; line = strchr(line, '\n'), line += line != NULL) {
        if (strncmp(line, key, n) || line[n] != ':') continue;
        char *value = line + n + 1;
        value += strspn(value, " \t");
        found = strndup(value, strcspn(value, "\n"));
    }
    free(all);
    return found;
}

float bloodcast_x_scale(void) {
    char *told = bloodcast_x_resource("Xft.dpi");
    float dpi = told ? strtof(told, NULL) : 96.0f;
    free(told);
    // In eighths, so that whole points stay near whole pixels.
    float scale = roundf(dpi / 96.0f * 8.0f) / 8.0f;
    return scale < 1.0f ? 1.0f : scale > 4.0f ? 4.0f : scale;
}

typedef struct { int32_t x, y, w, h; } Box;

// What a see-through window is made of, or 0.
static xcb_visualid_t see_through(void) {
    for (xcb_depth_iterator_t d = xcb_screen_allowed_depths_iterator(screen); d.rem; xcb_depth_next(&d)) {
        for (xcb_visualtype_iterator_t v = xcb_depth_visuals_iterator(d.data); d.data->depth == 32 && v.rem; xcb_visualtype_next(&v)) if (v.data->_class == XCB_VISUAL_CLASS_TRUE_COLOR && v.data->red_mask == 0xFF0000) return v.data->visual_id;
    }
    return 0;
}

// GNOME tells X11 where the pointer is only while that is over one of X11's own windows. But it puts a window that asks
// for no place on the display with the pointer. So we show it one that nobody sees, on a line of its own.
static void ask_gnome(int32_t *px, int32_t *py) {
    static uint64_t asked_at;
    static int32_t at_x, at_y;
    static bool told;
    uint64_t start = bloodcast_now_ns();
    // The palette asks more than once while it opens.
    if (!asked_at || start - asked_at > 300000000u) {
        xcb_visualid_t clear = see_through();
        xcb_connection_t *line = clear ? xcb_connect(NULL, NULL) : NULL;
        if (!line || xcb_connection_has_error(line)) {
            if (line) xcb_disconnect(line);
            return;
        }
        uint32_t probe = xcb_generate_id(line), colors = xcb_generate_id(line), type = bloodcast_x_atom("_NET_WM_WINDOW_TYPE_SPLASH"), never = 0;
        xcb_create_colormap(line, XCB_COLORMAP_ALLOC_NONE, colors, screen->root, clear);
        xcb_create_window(line, 32, probe, screen->root, 0, 0, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT, clear,
            XCB_CW_BACK_PIXEL | XCB_CW_BORDER_PIXEL | XCB_CW_EVENT_MASK | XCB_CW_COLORMAP, (uint32_t[]){ 0, 0, XCB_EVENT_MASK_STRUCTURE_NOTIFY, colors });
        xcb_change_property(line, XCB_PROP_MODE_REPLACE, probe, bloodcast_x_atom("_NET_WM_WINDOW_TYPE"), XCB_ATOM_ATOM, 32, 1, &type);
        // It never wants the keyboard.
        xcb_change_property(line, XCB_PROP_MODE_REPLACE, probe, bloodcast_x_atom("_NET_WM_USER_TIME"), XCB_ATOM_CARDINAL, 32, 1, &never);
        xcb_change_property(line, XCB_PROP_MODE_REPLACE, probe, XCB_ATOM_WM_HINTS, XCB_ATOM_WM_HINTS, 32, 9, (uint32_t[9]){ 1, 0, 1 });
        xcb_map_window(line, probe);
        xcb_flush(line);
        bool mapped = false;
        told = false;
        for (uint64_t now = start; !told && now - start < 150000000u && !xcb_connection_has_error(line); now = bloodcast_now_ns()) {
            xcb_generic_event_t *ev = xcb_poll_for_event(line);
            if (!ev) {
                poll(&(struct pollfd){ .fd = xcb_get_file_descriptor(line), .events = POLLIN }, 1, 20);
                continue;
            }
            uint8_t is = ev->response_type & 0x7F;
            mapped |= is == XCB_MAP_NOTIFY;
            // Where it was before it is shown says nothing.
            if (is == XCB_CONFIGURE_NOTIFY && mapped) {
                at_x = ((xcb_configure_notify_event_t *)ev)->x;
                at_y = ((xcb_configure_notify_event_t *)ev)->y;
                told = true;
            }
            free(ev);
        }
        xcb_disconnect(line);
        asked_at = bloodcast_now_ns();
    }
    if (told) *px = at_x, *py = at_y;
}

// The display that `w` is on. With none, or `at_pointer`, it is the one with the pointer.
static bool monitor_box(Window *w, bool at_pointer, Box *out, bool *primary) {
    int32_t px = 0, py = 0;
    xcb_randr_get_monitors_reply_t *all = randr_event ? xcb_randr_get_monitors_reply(x, xcb_randr_get_monitors(x, screen->root, 1), NULL) : NULL;
    if (at_pointer || !((XWindow *)w->own)->mapped) {
        xcb_query_pointer_reply_t *p = xcb_query_pointer_reply(x, xcb_query_pointer(x, screen->root), NULL);
        if (p) px = p->root_x, py = p->root_y;
        free(p);
        if (bloodcast_wl() && all && all->nMonitors > 1) ask_gnome(&px, &py);
    } else {
        px = (int32_t)((w->x + w->w_pt / 2) * w->scale);
        py = (int32_t)((w->y + w->h_pt / 2) * w->scale);
    }
    *out = (Box){ 0, 0, screen->width_in_pixels, screen->height_in_pixels };
    *primary = true;
    bool found = false;
    if (all) for (xcb_randr_monitor_info_iterator_t m = xcb_randr_get_monitors_monitors_iterator(all); m.rem; xcb_randr_monitor_info_next(&m)) {
        Box b = { m.data->x, m.data->y, m.data->width, m.data->height };
        bool holds = px >= b.x && px < b.x + b.w && py >= b.y && py < b.y + b.h;
        if (!holds && (found || !m.data->primary)) continue;
        *out = b;
        *primary = m.data->primary;
        found = holds;
        if (holds) break;
    }
    free(all);
    return true;
}

// Draws it smaller for a display that it is too large for. Some window managers push a window aside until all of its
// shadow is on the display too.
static void make_room(Window *w, Box on) {
    float scale = bloodcast_x_scale(), by = bloodcast_shrink(w, (float)on.w / scale, (float)on.h / scale, true);
    if (by < 1 && bloodcast_x_supports("_GTK_FRAME_EXTENTS")) by = bloodcast_shrink(w, (float)on.w / scale, (float)on.h / scale, false);
    bloodcast_window_sized(w, w->w_pt, w->h_pt, scale * by);
}

static bool x_display(Window *w, bool at_pointer, DisplayMetrics *out) {
    Box all, room;
    bool primary;
    monitor_box(w, at_pointer, &all, &primary);
    room = all;
    size_t len;
    uint32_t desk = number_property(screen->root, "_NET_CURRENT_DESKTOP", XCB_ATOM_CARDINAL);
    uint32_t *work = bloodcast_x_property(screen->root, bloodcast_x_atom("_NET_WORKAREA"), XCB_ATOM_CARDINAL, &len);
    if (work && len >= (desk + 1) * 16u) {
        int32_t *a = (int32_t *)work + desk * 4, right = a[0] + a[2], bottom = a[1] + a[3];
        Box r = { a[0] > all.x ? a[0] : all.x, a[1] > all.y ? a[1] : all.y, 0, 0 };
        r.w = (right < all.x + all.w ? right : all.x + all.w) - r.x;
        r.h = (bottom < all.y + all.h ? bottom : all.y + all.h) - r.y;
        if (r.w > all.w / 2 && r.h > all.h / 2) room = r;
    }
    free(work);
    if (!((XWindow *)w->own)->mapped) make_room(w, room);
    float s = w->scale;
    *out = (DisplayMetrics){
        .frame = { all.x / s, all.y / s, all.w / s, all.h / s }, .visible = { room.x / s, room.y / s, room.w / s, room.h / s },
        .scale = s, .flags = primary ? DISPLAY_IS_PRIMARY : 0,
    };
    return true;
}

// --- Windows

static uint32_t px(const Window *w, float pt) { return (uint32_t)lroundf(pt * w->scale); }

static void set_atoms(xcb_window_t id, const char *name, const char *const *values, uint32_t count) {
    xcb_atom_t all[8];
    for (uint32_t i = 0; i < count; i++) all[i] = bloodcast_x_atom(values[i]);
    xcb_change_property(x, XCB_PROP_MODE_REPLACE, id, bloodcast_x_atom(name), XCB_ATOM_ATOM, 32, count, all);
}

static void set_numbers(xcb_window_t id, const char *name, xcb_atom_t type, const uint32_t *values, uint32_t count) {
    xcb_change_property(x, XCB_PROP_MODE_REPLACE, id, bloodcast_x_atom(name), type, 32, count, values);
}

// The rectangles that make up one with round corners, in pixels from the window's corner.
static uint32_t round_box(const Window *w, xcb_rectangle_t *out, uint32_t cap) {
    int32_t m = (int32_t)px(w, w->margin_pt), full_w = (int32_t)px(w, w->w_pt), full_h = (int32_t)px(w, w->h_pt);
    int32_t r = w->look.panel_radius > 0 ? (int32_t)px(w, w->look.panel_radius) : 0;
    if ((uint32_t)(2 * r + 1) > cap) r = (int32_t)(cap - 1) / 2;
    uint32_t n = 0;
    out[n++] = (xcb_rectangle_t){ (int16_t)m, (int16_t)(m + r), (uint16_t)full_w, (uint16_t)(full_h - 2 * r) };
    for (int32_t i = 0; i < r; i++) {
        double up = r - i - 0.5;
        int32_t in = (int32_t)lround(r - sqrt(r * (double)r - up * up));
        out[n++] = (xcb_rectangle_t){ (int16_t)(m + in), (int16_t)(m + i), (uint16_t)(full_w - 2 * in), 1 };
        out[n++] = (xcb_rectangle_t){ (int16_t)(m + in), (int16_t)(m + full_h - 1 - i), (uint16_t)(full_w - 2 * in), 1 };
    }
    return n;
}

// Clicks beside the palette, on its shadow, go to what is below. Without see-through windows the corners are cut.
static void shape(Window *w) {
    XWindow *own = w->own;
    xcb_rectangle_t all[513];
    uint32_t n = round_box(w, all, 513);
    xcb_xfixes_region_t region = xcb_generate_id(x);
    xcb_xfixes_create_region(x, region, n, all);
    xcb_xfixes_set_window_shape_region(x, own->id, XCB_SHAPE_SK_INPUT, 0, 0, region);
    if (!w->on.alpha) xcb_xfixes_set_window_shape_region(x, own->id, XCB_SHAPE_SK_BOUNDING, 0, 0, region);
    xcb_xfixes_destroy_region(x, region);
    uint32_t m = px(w, w->margin_pt), edges[4] = { m, m, m, m };
    set_numbers(own->id, "_GTK_FRAME_EXTENTS", XCB_ATOM_CARDINAL, edges, 4);
}

static void place(Window *w) {
    XWindow *own = w->own;
    uint32_t full_w = px(w, w->w_pt + 2 * w->margin_pt), full_h = px(w, w->h_pt + 2 * w->margin_pt);
    int32_t at_x = (int32_t)lroundf((w->x - w->margin_pt) * w->scale), at_y = (int32_t)lroundf((w->y - w->margin_pt) * w->scale);
    xcb_size_hints_t hints = {};
    if (w->placed) {
        xcb_icccm_size_hints_set_position(&hints, 1, at_x, at_y);
        // The window manager is to put it there and not where it thinks best.
        xcb_icccm_size_hints_set_win_gravity(&hints, XCB_GRAVITY_STATIC);
    }
    xcb_icccm_size_hints_set_size(&hints, 1, (int32_t)full_w, (int32_t)full_h);
    // So is one that may not get any smaller than it is.
    bool fixed = (w->kind & WINDOW_KIND_MASK) == WINDOW_PANEL || (w->min_w >= w->w_pt && w->min_h >= w->h_pt);
    uint32_t min_w = fixed ? full_w : px(w, w->min_w + 2 * w->margin_pt), min_h = fixed ? full_h : px(w, w->min_h + 2 * w->margin_pt);
    xcb_icccm_size_hints_set_min_size(&hints, (int32_t)min_w, (int32_t)min_h);
    if (fixed) xcb_icccm_size_hints_set_max_size(&hints, (int32_t)full_w, (int32_t)full_h);
    xcb_icccm_set_wm_normal_hints(x, own->id, &hints);
    uint32_t values[4] = { (uint32_t)at_x, (uint32_t)at_y, full_w, full_h };
    if (w->placed) xcb_configure_window(x, own->id, XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, values);
    else xcb_configure_window(x, own->id, XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, values + 2);
    if (w->gpu) bloodcast_gpu_place(w->gpu, NULL, w->x * w->scale, w->y * w->scale, 1);
}

static void set_panel_states(xcb_window_t id) {
    static const char *const states[] = { "_NET_WM_STATE_ABOVE", "_NET_WM_STATE_SKIP_TASKBAR", "_NET_WM_STATE_SKIP_PAGER", "_NET_WM_STATE_STICKY" };
    set_atoms(id, "_NET_WM_STATE", states, 4);
}

static uint32_t depth_of(xcb_visualid_t visual) {
    for (xcb_depth_iterator_t d = xcb_screen_allowed_depths_iterator(screen); d.rem; xcb_depth_next(&d)) {
        for (xcb_visualtype_iterator_t v = xcb_depth_visuals_iterator(d.data); v.rem; xcb_visualtype_next(&v)) if (v.data->visual_id == visual) return d.data->depth;
    }
    return 0;
}

bool bloodcast_x_place(float *scale, xcb_rectangle_t *on, xcb_visualid_t *visual, uint8_t *depth) {
    Box all;
    bool primary;
    *scale = bloodcast_x_scale();
    monitor_box(NULL, true, &all, &primary);
    *on = (xcb_rectangle_t){ (int16_t)all.x, (int16_t)all.y, (uint16_t)all.w, (uint16_t)all.h };
    *visual = screen->root_visual;
    *depth = screen->root_depth;
    xcb_visualid_t clear = composited() ? see_through() : 0;
    if (!clear) return false;
    *visual = clear;
    *depth = 32;
    return true;
}

static void x_rename(Window *w) {
    XWindow *own = w->own;
    uint32_t len = (uint32_t)strlen(w->title);
    xcb_change_property(x, XCB_PROP_MODE_REPLACE, own->id, bloodcast_x_atom("_NET_WM_NAME"), bloodcast_x_atom("UTF8_STRING"), 8, len, w->title);
    xcb_change_property(x, XCB_PROP_MODE_REPLACE, own->id, XCB_ATOM_WM_NAME, XCB_ATOM_STRING, 8, len, w->title);
}

static bool x_open(Window *w) {
    if (!bloodcast_x()) return false;
    XWindow *own = calloc(1, sizeof *own);
    if (!own) return false;
    bool panel = (w->kind & WINDOW_KIND_MASK) == WINDOW_PANEL;
    xcb_visualid_t visual = composited() ? bloodcast_gpu_x11_visual() : 0;
    w->on.alpha = visual && (own->depth = depth_of(visual)) == 32;
    if (!w->on.alpha) {
        visual = screen->root_visual;
        own->depth = screen->root_depth;
    }
    w->scale = bloodcast_x_scale();
    w->margin_pt = w->on.alpha ? SHADOW_PT : 0;
    own->id = xcb_generate_id(x);
    own->colors = xcb_generate_id(x);
    xcb_create_colormap(x, XCB_COLORMAP_ALLOC_NONE, own->colors, screen->root, visual);
    uint32_t events = XCB_EVENT_MASK_KEY_PRESS | XCB_EVENT_MASK_KEY_RELEASE | XCB_EVENT_MASK_FOCUS_CHANGE | XCB_EVENT_MASK_STRUCTURE_NOTIFY | XCB_EVENT_MASK_EXPOSURE;
    if (!input_opcode) events |= XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE | XCB_EVENT_MASK_POINTER_MOTION;
    uint32_t values[] = { 0, 0, events, own->colors };
    xcb_create_window(x, (uint8_t)own->depth, own->id, screen->root, 0, 0, (uint16_t)px(w, w->w_pt + 2 * w->margin_pt), (uint16_t)px(w, w->h_pt + 2 * w->margin_pt), 0,
        XCB_WINDOW_CLASS_INPUT_OUTPUT, visual, XCB_CW_BACK_PIXEL | XCB_CW_BORDER_PIXEL | XCB_CW_EVENT_MASK | XCB_CW_COLORMAP, values);
    if (input_opcode) {
        struct { xcb_input_event_mask_t head; uint32_t mask; } want = { { XCB_INPUT_DEVICE_ALL_MASTER, 1 },
            XCB_INPUT_XI_EVENT_MASK_BUTTON_PRESS | XCB_INPUT_XI_EVENT_MASK_BUTTON_RELEASE | XCB_INPUT_XI_EVENT_MASK_MOTION | XCB_INPUT_XI_EVENT_MASK_ENTER | XCB_INPUT_XI_EVENT_MASK_LEAVE | XCB_INPUT_XI_EVENT_MASK_DEVICE_CHANGED };
        xcb_input_xi_select_events(x, own->id, 1, &want.head);
    }
    w->own = own;
    w->on.kind = BLOODCAST_GPU_X11;
    w->on.window = own->id;
    w->on.visual = visual;

    static const char *const protocols[] = { "WM_DELETE_WINDOW", "_NET_WM_PING" };
    set_atoms(own->id, "WM_PROTOCOLS", protocols, 2);
    // A dialog floats where other windows are tiled, and gets the keyboard, which a utility window may not.
    // Cinnamon and MATE put every dialog that belongs to no window into the list of windows, whatever its states say.
    bool plain = panel && (bloodcast_desktop_is("X-Cinnamon") || bloodcast_desktop_is("MATE"));
    // GNOME does too, but leaves out utility windows, which it also shows at once, and gives them the keyboard when asked.
    bool utility = panel && bloodcast_desktop() == DESKTOP_GNOME;
    const char *const types[] = { plain ? "_NET_WM_WINDOW_TYPE_NORMAL" : utility ? "_NET_WM_WINDOW_TYPE_UTILITY" : "_NET_WM_WINDOW_TYPE_DIALOG" };
    set_atoms(own->id, "_NET_WM_WINDOW_TYPE", types, 1);
    if (panel) {
        set_numbers(own->id, "_NET_WM_DESKTOP", XCB_ATOM_CARDINAL, (uint32_t[]){ 0xFFFFFFFFu }, 1);
    }
    // No frame and no title bar.
    set_numbers(own->id, "_MOTIF_WM_HINTS", bloodcast_x_atom("_MOTIF_WM_HINTS"), (uint32_t[]){ 2, 0, 0, 0, 0 }, 5);
    set_numbers(own->id, "_NET_WM_PID", XCB_ATOM_CARDINAL, (uint32_t[]){ (uint32_t)getpid() }, 1);
    static const char class[] = "bloodcast\0Bloodcast";
    xcb_change_property(x, XCB_PROP_MODE_REPLACE, own->id, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8, sizeof class, class);
    xcb_icccm_wm_hints_t hints = {};
    xcb_icccm_wm_hints_set_input(&hints, 1);
    xcb_icccm_wm_hints_set_normal(&hints);
    xcb_icccm_set_wm_hints(x, own->id, &hints);
    char host[256];
    if (gethostname(host, sizeof host) == 0) xcb_change_property(x, XCB_PROP_MODE_REPLACE, own->id, XCB_ATOM_WM_CLIENT_MACHINE, XCB_ATOM_STRING, 8, (uint32_t)strnlen(host, sizeof host), host);
    x_rename(w);
    place(w);
    shape(w);
    xcb_flush(x);
    return true;
}

// Other windows take the keyboard when they are clicked, but the bare desktop may not. X11 tells of every click. On
// Wayland it only tells of those on windows of X11, so there a clear one lies on the desktop while the palette is open.
static void watch_clicks(Window *w, bool on) {
    if (!bloodcast_wl()) {
        if (!input_opcode) return;
        struct { xcb_input_event_mask_t head; uint32_t mask; } want = { { XCB_INPUT_DEVICE_ALL_MASTER, 1 }, on ? XCB_INPUT_XI_EVENT_MASK_RAW_BUTTON_PRESS : 0 };
        xcb_input_xi_select_events(x, screen->root, 1, &want.head);
        return;
    }
    if (under) xcb_destroy_window(x, under);
    under = 0;
    xcb_get_geometry_reply_t *all = on && w->on.alpha ? xcb_get_geometry_reply(x, xcb_get_geometry(x, screen->root), NULL) : NULL;
    if (!all) return;
    under = xcb_generate_id(x);
    xcb_create_window(x, 32, under, screen->root, 0, 0, all->width, all->height, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT, w->on.visual,
        XCB_CW_BACK_PIXEL | XCB_CW_BORDER_PIXEL | XCB_CW_EVENT_MASK | XCB_CW_COLORMAP, (uint32_t[]){ 0, 0, XCB_EVENT_MASK_BUTTON_PRESS, ((XWindow *)w->own)->colors });
    static const char *const types[] = { "_NET_WM_WINDOW_TYPE_DESKTOP" };
    set_atoms(under, "_NET_WM_WINDOW_TYPE", types, 1);
    // It never wants the keyboard.
    set_numbers(under, "WM_HINTS", XCB_ATOM_WM_HINTS, (uint32_t[]){ 1, 0, 1, 0, 0, 0, 0, 0, 0 }, 9);
    xcb_map_window(x, under);
    free(all);
}

static void x_close(Window *w) {
    XWindow *own = w->own;
    bloodcast_cancel(own->insist);
    if (own->mapped && (w->kind & WINDOW_KIND_MASK) == WINDOW_PANEL) watch_clicks(w, false);
    xcb_destroy_window(x, own->id);
    xcb_free_colormap(x, own->colors);
    xcb_flush(x);
    free(own);
}

// The user moved it, and its glass shows something else now.
static void moved(Window *w) {
    XWindow *own = w->own;
    xcb_translate_coordinates_reply_t *at = xcb_translate_coordinates_reply(x, xcb_translate_coordinates(x, own->id, screen->root, 0, 0), NULL);
    float left = at ? at->dst_x / w->scale + w->margin_pt : w->x, top = at ? at->dst_y / w->scale + w->margin_pt : w->y;
    free(at);
    if (left == w->x && top == w->y) return;
    w->x = left;
    w->y = top;
    if (w->gpu) bloodcast_gpu_place(w->gpu, NULL, w->x * w->scale, w->y * w->scale, 1);
    if (own->mapped) bloodcast_draw_again(w);
}

static void insist(void *window) {
    Window *w = window;
    XWindow *own = w->own;
    own->insist = 0;
    // While it puts its frame around a window, the window manager may have it in a corner for a moment, and not say
    // when that is over.
    if ((w->kind & WINDOW_KIND_MASK) != WINDOW_PANEL) moved(w);
    if (!w->visible || w->focused) return;
    // Some window managers leave a window that asks without the keyboard. The palette is nothing without it.
    if (bloodcast_wl()) {
        // GNOME gives it to nobody while it closes its overview, and doesn't hear of it when X11 does.
        bloodcast_x_tell(own->id, "_NET_ACTIVE_WINDOW", 2, bloodcast_x_time(), 0);
        if (++own->asked < 8) own->insist = bloodcast_after(120, insist, w);
        return;
    }
    xcb_set_input_focus(x, XCB_INPUT_FOCUS_PARENT, own->id, XCB_CURRENT_TIME);
    xcb_flush(x);
}

static void center(Window *w) {
    Box on;
    bool primary;
    if (!monitor_box(w, true, &on, &primary)) return;
    make_room(w, on);
    w->x = floorf((on.x + (on.w - w->w_pt * w->scale) / 2) / w->scale);
    w->y = floorf((on.y + (on.h - w->h_pt * w->scale) / 2) / w->scale);
    w->placed = true;
}

static void x_point(Window *w, bool text) {
    // GNOME's own arrow for X11 keeps the size it had before the display's scale was changed.
    xcb_cursor_t arrow = bloodcast_wl() ? bloodcast_x_pointer(POINTER_ARROW) : XCB_NONE;
    xcb_change_window_attributes(x, ((XWindow *)w->own)->id, XCB_CW_CURSOR, (uint32_t[]){ text ? bloodcast_x_pointer(POINTER_TEXT) : arrow });
    xcb_flush(x);
}

static void x_show(Window *w) {
    XWindow *own = w->own;
    dismissed = false;
    look_at_spare_keys();
    xcb_timestamp_t now = bloodcast_x_time();
    set_numbers(own->id, "_NET_WM_USER_TIME", XCB_ATOM_CARDINAL, &now, 1);
    if (!own->mapped) {
        // Its glass needs to know where it will be, so that is not left to the window manager.
        if (!w->placed) center(w);
        place(w);
        shape(w);
        x_point(w, w->over_text);
        if (w->gpu) bloodcast_gpu_before_show(w->gpu);
        if ((w->kind & WINDOW_KIND_MASK) == WINDOW_PANEL) {
            // The window manager took the states away when it was closed.
            set_panel_states(own->id);
            watch_clicks(w, true);
        }
        xcb_map_window(x, own->id);
        own->mapped = true;
    }
    if (managed()) bloodcast_x_tell(own->id, "_NET_ACTIVE_WINDOW", 2, now, 0);
    else {
        uint32_t above = XCB_STACK_MODE_ABOVE;
        xcb_configure_window(x, own->id, XCB_CONFIG_WINDOW_STACK_MODE, &above);
    }
    bloodcast_cancel(own->insist);
    own->asked = 0;
    own->insist = bloodcast_after(managed() ? 120 : 1, insist, w);
    xcb_flush(x);
}

static void x_hide(Window *w) {
    XWindow *own = w->own;
    bloodcast_cancel(own->insist);
    own->insist = 0;
    own->mapped = false;
    xcb_unmap_window(x, own->id);
    // The window manager is told as well, in case it had it out of sight already.
    xcb_unmap_notify_event_t ev = { .response_type = XCB_UNMAP_NOTIFY, .event = screen->root, .window = own->id };
    xcb_send_event(x, 0, screen->root, XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY | XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT, (const char *)&ev);
    if ((w->kind & WINDOW_KIND_MASK) == WINDOW_PANEL) watch_clicks(w, false);
    xcb_flush(x);
}

static void x_resize(Window *w) {
    place(w);
    shape(w);
    xcb_flush(x);
}

static void x_move(Window *w) {
    place(w);
    xcb_flush(x);
}

static bool x_ready_for(Window *w) { return ((XWindow *)w->own)->mapped; }
static void x_before(Window *w) { (void)w; }

static void x_after(Window *w) {
    if (w->active) bloodcast_tick_in(w, 1000 / 60);
}

static void x_drag(Window *w) {
    xcb_query_pointer_reply_t *at = xcb_query_pointer_reply(x, xcb_query_pointer(x, screen->root), NULL);
    if (!at) return;
    // The window manager takes over the pointer, which a press has given to us.
    if (input_opcode) xcb_input_xi_ungrab_device(x, XCB_CURRENT_TIME, master_pointer);
    xcb_ungrab_pointer(x, XCB_CURRENT_TIME);
    xcb_client_message_event_t ev = { .response_type = XCB_CLIENT_MESSAGE, .format = 32, .window = ((XWindow *)w->own)->id, .type = bloodcast_x_atom("_NET_WM_MOVERESIZE"),
        .data.data32 = { (uint32_t)at->root_x, (uint32_t)at->root_y, 8, 1, 1 } };
    xcb_send_event(x, 0, screen->root, XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY | XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT, (const char *)&ev);
    xcb_flush(x);
    // Nobody tells us any more when it is let go.
    bloodcast_push_point(w, EV_UP, 0, -1, -1);
    free(at);
}

const Backend bloodcast_x11 = {
    .open = x_open, .close = x_close, .show = x_show, .hide = x_hide, .resize = x_resize, .rename = x_rename, .move = x_move,
    .ready = x_ready_for, .before_frame = x_before, .after_frame = x_after, .display = x_display, .drag = x_drag, .point = x_point,
};

// --- Events

static void window_event(Window *w, xcb_generic_event_t *ev) {
    XWindow *own = w->own;
    switch (ev->response_type & 0x7F) {
        case XCB_KEY_PRESS: {
            xcb_key_press_event_t *k = (void *)ev;
            xcb_keysym_t sym = lent_to(k);
            if (sym) {
                Press p = bloodcast_press_for(k->detail, sym, k->state & 0xFF);
                bloodcast_press(w, &keyboard, &p);
            } else {
                renew_keys();
                bloodcast_key_down(w, &keyboard, k->detail, held == k->detail);
            }
            held = k->detail;
            break;
        }
        case XCB_KEY_RELEASE:
            if (held == ((xcb_key_release_event_t *)ev)->detail) held = 0;
            bloodcast_key_up(w, &keyboard, ((xcb_key_release_event_t *)ev)->detail);
            break;
        case XCB_FOCUS_IN: case XCB_FOCUS_OUT: {
            xcb_focus_in_event_t *f = (void *)ev;
            // While somebody's shortcut is pressed the keyboard is only borrowed.
            if (f->mode == XCB_NOTIFY_MODE_GRAB || f->mode == XCB_NOTIFY_MODE_UNGRAB || f->detail >= XCB_NOTIFY_DETAIL_POINTER) break;
            held = 0;
            if ((w->kind & WINDOW_KIND_MASK) != WINDOW_PANEL) moved(w);
            bloodcast_set_focus(w, (ev->response_type & 0x7F) == XCB_FOCUS_IN);
            break;
        }
        case XCB_BUTTON_PRESS: case XCB_BUTTON_RELEASE: {
            xcb_button_press_event_t *b = (void *)ev;
            button(w, (ev->response_type & 0x7F) == XCB_BUTTON_PRESS, b->detail, b->event_x, b->event_y);
            break;
        }
        case XCB_MOTION_NOTIFY: {
            xcb_motion_notify_event_t *m = (void *)ev;
            bloodcast_push_point(w, EV_MOVE, bloodcast_keyboard_mods(&keyboard), inside(w, m->event_x), inside(w, m->event_y));
            bloodcast_over(w, true, inside(w, m->event_x), inside(w, m->event_y));
            break;
        }
        case XCB_CONFIGURE_NOTIFY: {
            xcb_configure_notify_event_t *c = (void *)ev;
            if ((w->kind & WINDOW_KIND_MASK) != WINDOW_PANEL) moved(w);
            float w_pt = c->width / w->scale - 2 * w->margin_pt, h_pt = c->height / w->scale - 2 * w->margin_pt;
            // Sizes that came from us come back rounded to pixels.
            if (fabsf(w_pt - w->w_pt) < 1.0f && fabsf(h_pt - w->h_pt) < 1.0f) break;
            if ((w->kind & WINDOW_KIND_MASK) == WINDOW_PANEL) break; // A tiling window manager has its own idea of it.
            bloodcast_window_sized(w, w_pt, h_pt, w->scale);
            shape(w);
            break;
        }
        case XCB_EXPOSE:
            if (((xcb_expose_event_t *)ev)->count == 0 && own->mapped) bloodcast_draw_again(w);
            break;
        case XCB_CLIENT_MESSAGE: {
            xcb_client_message_event_t *m = (void *)ev;
            if (m->type != bloodcast_x_atom("WM_PROTOCOLS")) break;
            if (m->data.data32[0] == bloodcast_x_atom("WM_DELETE_WINDOW")) bloodcast_push(w, (HostEvent){ .kind = EV_QUIT });
            else if (m->data.data32[0] == bloodcast_x_atom("_NET_WM_PING")) {
                m->window = screen->root;
                xcb_send_event(x, 0, screen->root, XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY | XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT, (const char *)m);
            }
            break;
        }
    }
}

static xcb_window_t about(const xcb_generic_event_t *ev) {
    switch (ev->response_type & 0x7F) {
        case XCB_KEY_PRESS: case XCB_KEY_RELEASE: case XCB_BUTTON_PRESS: case XCB_BUTTON_RELEASE: case XCB_MOTION_NOTIFY: return ((const xcb_key_press_event_t *)ev)->event;
        case XCB_FOCUS_IN: case XCB_FOCUS_OUT: return ((const xcb_focus_in_event_t *)ev)->event;
        case XCB_CONFIGURE_NOTIFY: return ((const xcb_configure_notify_event_t *)ev)->window;
        case XCB_EXPOSE: return ((const xcb_expose_event_t *)ev)->window;
        case XCB_CLIENT_MESSAGE: return ((const xcb_client_message_event_t *)ev)->window;
        default: return 0;
    }
}

static void rescale(void) {
    float scale = bloodcast_x_scale();
    for (Window **w = bloodcast_windows(); *w; w++) {
        if ((*w)->with != &bloodcast_x11 || (*w)->scale == scale) continue;
        bloodcast_window_sized(*w, (*w)->w_pt, (*w)->h_pt, scale);
        x_resize(*w);
    }
}

void bloodcast_x_event(xcb_generic_event_t *ev) {
    uint8_t type = ev->response_type & 0x7F;
    if (type == 0) return; // An error. Windows of others come and go while we look at them.
    if (xkb_event && type == xkb_event) return keyboard_event(ev);
    if (type == XCB_BUTTON_PRESS && under && ((xcb_button_press_event_t *)ev)->event == under) return clicked_somewhere();
    if (type == XCB_GE_GENERIC && input_opcode && ((xcb_ge_generic_event_t *)ev)->extension == input_opcode) return pointer_event(ev);
    if (type == XCB_PROPERTY_NOTIFY && ((xcb_property_notify_event_t *)ev)->window == screen->root && ((xcb_property_notify_event_t *)ev)->atom == XCB_ATOM_RESOURCE_MANAGER) {
        rescale();
        bloodcast_x_pointers_changed();
    }
    xcb_window_t id = about(ev);
    Window *w = id ? window_with(id) : NULL;
    if (w) return window_event(w, ev);
    for (int i = 0; i < listener_count; i++) if (listeners[i](ev)) return;
}

static bool process(void) {
    bool any = false;
    for (xcb_generic_event_t *ev; (ev = xcb_poll_for_event(x)); free(ev)) {
        bloodcast_x_event(ev);
        any = true;
    }
    if (xcb_connection_has_error(x)) {
        // The session is over.
        bloodcast_unwatch(xcb_get_file_descriptor(x));
        for (Window **w = bloodcast_windows(); *w; w++) bloodcast_push(*w, (HostEvent){ .kind = EV_QUIT, .mods = 1 });
        bloodcast_wake_loop();
        if (!bloodcast_windows()[0]) exit(0);
        return false;
    }
    xcb_flush(x);
    return any;
}

static void x_ready(void *unused) {
    (void)unused;
    process();
}

xcb_connection_t *bloodcast_x(void) {
    static bool tried;
    if (tried) return x;
    tried = true;
    int number;
    xcb_connection_t *made = xcb_connect(NULL, &number);
    if (xcb_connection_has_error(made)) {
        xcb_disconnect(made);
        return NULL;
    }
    x = made;
    xcb_screen_iterator_t s = xcb_setup_roots_iterator(xcb_get_setup(x));
    while (number-- > 0 && s.rem > 1) xcb_screen_next(&s);
    screen = s.data;
    xcb_prefetch_extension_data(x, &xcb_xfixes_id);
    xcb_prefetch_extension_data(x, &xcb_randr_id);
    xcb_prefetch_extension_data(x, &xcb_input_id);
    helper = xcb_generate_id(x);
    uint32_t events = XCB_EVENT_MASK_PROPERTY_CHANGE;
    xcb_create_window(x, 0, helper, screen->root, -1, -1, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_ONLY, XCB_COPY_FROM_PARENT, XCB_CW_EVENT_MASK, &events);
    xcb_change_window_attributes(x, screen->root, XCB_CW_EVENT_MASK, &events);
    const xcb_query_extension_reply_t *there = xcb_get_extension_data(x, &xcb_xfixes_id);
    if (there && there->present) {
        fixes_event = there->first_event;
        free(xcb_xfixes_query_version_reply(x, xcb_xfixes_query_version(x, 5, 0), NULL));
    }
    there = xcb_get_extension_data(x, &xcb_randr_id);
    if (there && there->present) {
        xcb_randr_query_version_reply_t *got = xcb_randr_query_version_reply(x, xcb_randr_query_version(x, 1, 5), NULL);
        if (got && (got->major_version > 1 || got->minor_version >= 5)) randr_event = there->first_event;
        free(got);
    }
    open_keyboard();
    open_pointer();
    bloodcast_watch(xcb_get_file_descriptor(x), x_ready, NULL);
    bloodcast_each_turn(process);
    return x;
}
