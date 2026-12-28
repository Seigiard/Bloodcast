// Input methods, which Chinese, Japanese, Korean and much more is written with. On Wayland the desktop stands between
// them and us. X11 has nothing of the kind that is any good, nor have some Wayland desktops. There we speak to IBus over
// the session's bus, and Fcitx answers to the same words.
#include "settings.h"
#include "window.h"
#include "wayland-protocols.h"
#include <math.h>

#define PORTAL "org.freedesktop.portal.IBus"
#define CONTEXT "org.freedesktop.IBus.InputContext"

typedef struct zwp_text_input_v3 TextInput;

static enum { NOT_KNOWN, NONE, BUS, DESKTOP } way;
static bool looks;    // for the way, just now
static Window *in;    // the window with the place that is written in, as far as the input method knows

static void moved_on(void);

static Window *window_in_use(void) {
    for (Window **w = bloodcast_windows(); *w; w++) {
        if (!(*w)->with || !(*w)->focused) continue;
        // The palette always has a place to write in. Its first key may come before Blood says where.
        return (*w)->ime_told ? (*w)->ime.active ? *w : NULL : ((*w)->kind & WINDOW_KIND_MASK) == WINDOW_PANEL ? *w : NULL;
    }
    return NULL;
}

// --- The desktop's own way

static TextInput *writes;
static struct wl_surface *entered;
static bool enabled;
static struct { int32_t x, y, w, h; } told_at;
static struct { char *text, *commit; int32_t from, to; } comes; // until all of it is there

static void tell_desktop_where(bool always) {
    float by = bloodcast_wl_shrink(in);
    int32_t x = (int32_t)lroundf((in->ime.x + in->margin_pt) * by), y = (int32_t)lroundf((in->ime.y + in->margin_pt) * by), w = (int32_t)fmaxf(in->ime.w * by, 1), h = (int32_t)fmaxf(in->ime.h * by, 1);
    bool same = x == told_at.x && y == told_at.y && w == told_at.w && h == told_at.h;
    if (same && !always) return;
    told_at.x = x, told_at.y = y, told_at.w = w, told_at.h = h;
    if (in->ime_told) zwp_text_input_v3_set_cursor_rectangle(writes, x, y, w, h);
    zwp_text_input_v3_commit(writes);
}

static void enable(void) {
    if (enabled || !in || !entered || entered != bloodcast_wl_surface()) return;
    enabled = true;
    zwp_text_input_v3_enable(writes);
    zwp_text_input_v3_set_content_type(writes, ZWP_TEXT_INPUT_V3_CONTENT_HINT_NONE, ZWP_TEXT_INPUT_V3_CONTENT_PURPOSE_NORMAL);
    tell_desktop_where(true);
}

static void disable(void) {
    if (!enabled) return;
    enabled = false;
    zwp_text_input_v3_disable(writes);
    zwp_text_input_v3_commit(writes);
}

static void on_enter(void *data, TextInput *t, struct wl_surface *surface) {
    (void)data, (void)t;
    entered = surface;
    if (way == DESKTOP) enable();
}

static void on_leave(void *data, TextInput *t, struct wl_surface *surface) {
    (void)data, (void)t, (void)surface;
    disable();
    entered = NULL;
    if (way == DESKTOP && in) bloodcast_compose(in, "", 0, 0);
}

static void on_text(void *data, TextInput *t, const char *text, int32_t from, int32_t to) {
    (void)data, (void)t;
    free(comes.text);
    comes.text = text ? strdup(text) : NULL;
    comes.from = from, comes.to = to;
}

static void on_commit(void *data, TextInput *t, const char *text) {
    (void)data, (void)t;
    free(comes.commit);
    comes.commit = text ? strdup(text) : NULL;
}

// Only programs that tell what is around the place to write in are asked to delete some of it.
static void on_delete(void *data, TextInput *t, uint32_t before, uint32_t after) { (void)data, (void)t, (void)before, (void)after; }

static void on_done(void *data, TextInput *t, uint32_t serial) {
    (void)data, (void)t, (void)serial;
    if (enabled && in) {
        if (comes.commit && *comes.commit) bloodcast_commit(in, comes.commit);
        bloodcast_compose(in, comes.text ? comes.text : "", comes.from, comes.to);
    }
    free(comes.text), free(comes.commit);
    comes.text = comes.commit = NULL;
}

static const struct zwp_text_input_v3_listener text_events = { on_enter, on_leave, on_text, on_commit, on_delete, on_done };

// --- IBus

static char *context; // what it calls ours
static bool asks;     // for one
static bool anew;     // it has not answered since it was asked for another one
static bool hangs;    // it takes so long that it is better to do without
static int deaf;      // answers to come until nothing is said any more about what was written in the last place

// The keys that are not done yet, in the order they were pressed.
typedef struct { Window *w; Keyboard *k; Press p; uintptr_t id; uint64_t at; enum { WAITS, ASKED, TAKEN, FREE } now; } Key;
static Key keys[64];
static int key_count;
static uintptr_t last_id;
static uint64_t took_at; // when it last took one

static DBusMessage *to_context(const char *what) {
    DBusMessage *m = dbus_message_new_method_call(PORTAL, context, CONTEXT, what);
    if (m) dbus_message_set_auto_start(m, false);
    return m;
}

static void say(DBusMessage *m) {
    if (!m) return;
    dbus_message_set_no_reply(m, true);
    dbus_connection_send(bloodcast_bus(), m, NULL);
    dbus_message_unref(m);
}

static void ask_about(Key *key);

// Does what is next with the keys. IBus is asked about one at a time, as it mixes up those that come close together.
static void go_on(void) {
    while (key_count && keys[0].now >= TAKEN) {
        Key key = keys[0];
        memmove(keys, keys + 1, (size_t)--key_count * sizeof *keys);
        if (key.now == FREE && !key.p.up && key.w) bloodcast_pressed(key.w, key.k, &key.p);
    }
    if (!key_count || keys[0].now != WAITS || looks || asks) return;
    if (context && keys[0].w && keys[0].w == in) return ask_about(&keys[0]);
    keys[0].now = FREE;
    go_on();
}

static void lost(void) {
    // It may come to itself again, and should not go on with what we no longer show.
    if (context) say(to_context("Reset")), say(to_context("FocusOut"));
    free(context);
    context = NULL;
    asks = false;
    way = NONE;
    for (int i = 0; i < key_count; i++) if (keys[i].now != TAKEN) keys[i].now = FREE;
    if (in) bloodcast_compose(in, "", 0, 0);
    in = NULL;
    go_on();
}

static void ask_for_context(void);

static void key_answered(DBusMessage *answer, void *id) {
    dbus_bool_t taken = false;
    bool heard = answer && dbus_message_get_args(answer, NULL, DBUS_TYPE_BOOLEAN, &taken, DBUS_TYPE_INVALID);
    Key *key = NULL;
    for (int i = 0; i < key_count; i++) if (keys[i].id == (uintptr_t)id && keys[i].now == ASKED) key = &keys[i];
    if (!key) return;
    if (heard) {
        anew = false;
        key->now = taken ? TAKEN : FREE;
        if (taken) took_at = bloodcast_now_ns();
        return go_on();
    }
    hangs = bloodcast_now_ns() - key->at > 500000000;
    if (hangs || anew) return lost();
    // It was started again, and knows nothing of us.
    anew = true;
    free(context);
    context = NULL;
    for (int i = 0; i < key_count; i++) if (keys[i].now == ASKED) keys[i].now = WAITS;
    if (in) bloodcast_compose(in, "", 0, 0);
    ask_for_context();
}

static void ask_about(Key *key) {
    DBusMessage *m = to_context("ProcessKeyEvent");
    uint32_t code = key->p.code - 8, held = key->p.held | (key->p.up ? 1u << 30 : 0);
    if (m) dbus_message_append_args(m, DBUS_TYPE_UINT32, &key->p.sym, DBUS_TYPE_UINT32, &code, DBUS_TYPE_UINT32, &held, DBUS_TYPE_INVALID);
    key->now = ASKED;
    key->at = bloodcast_now_ns();
    bloodcast_ask(bloodcast_bus(), m, 1000, key_answered, (void *)key->id);
}

static void tell_ibus_where(void) {
    if (!in->ime_told) return;
    bool on_x = in->with == &bloodcast_x11;
    float by = on_x ? in->scale : bloodcast_wl_shrink(in), from_x = 0, from_y = 0, left = in->x + in->ime.x, top = in->y + in->ime.y, high = in->ime.h;
    // Its list comes through Xwayland and would be behind the palette. So it has to find room below or above that.
    if (!on_x && (in->kind & WINDOW_KIND_MASK) == WINDOW_PANEL) top = in->y, high = in->h_pt;
    if (!on_x) bloodcast_wl_origin(in, &from_x, &from_y);
    int32_t x = (int32_t)lroundf(from_x + left * by), y = (int32_t)lroundf(from_y + top * by), w = (int32_t)lroundf(fmaxf(in->ime.w, 1) * by), h = (int32_t)lroundf(high * by);
    if (x == told_at.x && y == told_at.y && w == told_at.w && h == told_at.h) return;
    told_at.x = x, told_at.y = y, told_at.w = w, told_at.h = h;
    DBusMessage *m = to_context("SetCursorLocation");
    if (m) dbus_message_append_args(m, DBUS_TYPE_INT32, &x, DBUS_TYPE_INT32, &y, DBUS_TYPE_INT32, &w, DBUS_TYPE_INT32, &h, DBUS_TYPE_INVALID);
    say(m);
}

static void hears_again(DBusMessage *answer, void *unused) { (void)answer, (void)unused, deaf--; }

static void leave_ibus(void) {
    if (!context) return;
    say(to_context("Reset"));
    deaf++;
    bloodcast_ask(bloodcast_bus(), to_context("FocusOut"), 1000, hears_again, NULL);
}

static void enter_ibus(void) {
    if (!context) return;
    memset(&told_at, 0xFF, sizeof told_at);
    say(to_context("FocusIn"));
    tell_ibus_where();
}

// The text in what IBus calls one, which is a list with a name in front, and the part of it that is being chosen.
static const char *text_in(DBusMessageIter *all, int32_t *from, int32_t *to) {
    DBusMessageIter it, text, list, mark;
    const char *words = "";
    if (dbus_message_iter_get_arg_type(all) != DBUS_TYPE_VARIANT) return words;
    dbus_message_iter_recurse(all, &it);
    if (dbus_message_iter_get_arg_type(&it) != DBUS_TYPE_STRUCT) return words;
    dbus_message_iter_recurse(&it, &text);
    if (!dbus_message_iter_next(&text) || !dbus_message_iter_next(&text) || dbus_message_iter_get_arg_type(&text) != DBUS_TYPE_STRING) return words;
    dbus_message_iter_get_basic(&text, &words);
    if (!from || !dbus_message_iter_next(&text) || dbus_message_iter_get_arg_type(&text) != DBUS_TYPE_VARIANT) return words;
    dbus_message_iter_recurse(&text, &it);
    if (dbus_message_iter_get_arg_type(&it) != DBUS_TYPE_STRUCT) return words;
    dbus_message_iter_recurse(&it, &list);
    if (!dbus_message_iter_next(&list) || !dbus_message_iter_next(&list) || dbus_message_iter_get_arg_type(&list) != DBUS_TYPE_ARRAY) return words;
    for (dbus_message_iter_recurse(&list, &mark); dbus_message_iter_get_arg_type(&mark) == DBUS_TYPE_VARIANT; dbus_message_iter_next(&mark)) {
        DBusMessageIter one, part;
        uint32_t is[4] = { 0 };
        dbus_message_iter_recurse(&mark, &one);
        if (dbus_message_iter_get_arg_type(&one) != DBUS_TYPE_STRUCT) continue;
        dbus_message_iter_recurse(&one, &part);
        for (int i = -2; i < 4; i++, dbus_message_iter_next(&part)) if (i >= 0 && dbus_message_iter_get_arg_type(&part) == DBUS_TYPE_UINT32) dbus_message_iter_get_basic(&part, &is[i]);
        // Kind, color, from, to. The kind is a background, which the part being chosen has.
        if (is[0] == 3 && is[3] > is[2]) *from = (int32_t)is[2], *to = (int32_t)is[3];
    }
    return words;
}

static int32_t bytes_of(const char *text, int32_t characters) {
    int32_t at = 0;
    for (int32_t i = 0; i < characters && text[at]; i++) for (at++; (text[at] & 0xC0) == 0x80;) at++;
    return at;
}

static DBusHandlerResult heard(DBusConnection *bus, DBusMessage *m, void *unused) {
    (void)bus, (void)unused;
    if (!context || dbus_message_get_type(m) != DBUS_MESSAGE_TYPE_SIGNAL || !dbus_message_has_interface(m, CONTEXT) || !dbus_message_has_path(m, context)) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    if (!in || deaf) return DBUS_HANDLER_RESULT_HANDLED;
    const char *what = dbus_message_get_member(m);
    DBusMessageIter all;
    dbus_message_iter_init(m, &all);
    if (!strcmp(what, "CommitText")) bloodcast_commit(in, text_in(&all, NULL, NULL));
    else if (!strcmp(what, "UpdatePreeditText")) {
        int32_t from = -1, to = -1;
        uint32_t caret = 0;
        dbus_bool_t shows = true;
        const char *text = text_in(&all, &from, &to);
        if (dbus_message_iter_next(&all) && dbus_message_iter_get_arg_type(&all) == DBUS_TYPE_UINT32) dbus_message_iter_get_basic(&all, &caret);
        if (dbus_message_iter_next(&all) && dbus_message_iter_get_arg_type(&all) == DBUS_TYPE_BOOLEAN) dbus_message_iter_get_basic(&all, &shows);
        if (from < 0) from = to = (int32_t)caret;
        bloodcast_compose(in, shows ? text : "", bytes_of(text, from), bytes_of(text, to));
    } else if (!strcmp(what, "HidePreeditText")) bloodcast_compose(in, "", 0, 0);
    else if (!strcmp(what, "ForwardKeyEvent")) {
        uint32_t sym, code, held;
        if (dbus_message_get_args(m, NULL, DBUS_TYPE_UINT32, &sym, DBUS_TYPE_UINT32, &code, DBUS_TYPE_UINT32, &held, DBUS_TYPE_INVALID) && !(held & 1u << 30)) {
            Press p = bloodcast_press_for(code + 8, sym, held & 0xFF);
            bloodcast_pressed(in, in->with == &bloodcast_x11 ? bloodcast_x_keyboard() : bloodcast_wl_keyboard(), &p);
        }
    }
    return DBUS_HANDLER_RESULT_HANDLED;
}

static void got_context(DBusMessage *answer, void *unused) {
    (void)unused;
    const char *path;
    if (!asks) return;
    asks = false;
    if (!answer || !dbus_message_get_args(answer, NULL, DBUS_TYPE_OBJECT_PATH, &path, DBUS_TYPE_INVALID)) return lost();
    context = strdup(path);
    DBusMessage *can = to_context("SetCapabilities");
    uint32_t what = 1 | 8; // We show what is not decided yet, and tell when we have the keyboard.
    if (can) dbus_message_append_args(can, DBUS_TYPE_UINT32, &what, DBUS_TYPE_INVALID);
    say(can);
    in = NULL; // It knows nothing of that yet.
    moved_on();
}

static void ask_for_context(void) {
    static bool listens;
    if (context || asks) return;
    asks = true;
    if (!listens) dbus_connection_add_filter(bloodcast_bus(), heard, NULL, NULL);
    listens = true;
    DBusMessage *m = dbus_message_new_method_call(PORTAL, "/org/freedesktop/IBus", "org.freedesktop.IBus.Portal", "CreateInputContext");
    const char *us = "bloodcast";
    if (m) dbus_message_append_args(m, DBUS_TYPE_STRING, &us, DBUS_TYPE_INVALID);
    bloodcast_ask(bloodcast_bus(), m, 500, got_context, NULL);
}

// --- Which way

static void settle(int on) {
    looks = false;
    if ((int)way != on) {
        if (way == DESKTOP) disable();
        way = on;
        in = NULL;
    }
    if (way == BUS) ask_for_context();
    moved_on();
}

static void ask_owned(const char *name, void (*done)(DBusMessage *, void *), void *data) {
    DBusMessage *m = dbus_message_new_method_call(DBUS_SERVICE_DBUS, DBUS_PATH_DBUS, DBUS_INTERFACE_DBUS, "NameHasOwner");
    if (m) dbus_message_append_args(m, DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID);
    bloodcast_ask(bloodcast_bus(), m, 1000, done, data);
}

static bool yes(DBusMessage *answer) {
    dbus_bool_t is = false;
    return answer && dbus_message_get_args(answer, NULL, DBUS_TYPE_BOOLEAN, &is, DBUS_TYPE_INVALID) && is;
}

// KDE only passes keys on to an input method that was chosen in its settings, under Virtual Keyboard.
static void kde_answered(DBusMessage *answer, void *unused) {
    (void)unused;
    DBusMessageIter all, value;
    dbus_bool_t is = true;
    if (answer && dbus_message_iter_init(answer, &all) && dbus_message_iter_get_arg_type(&all) == DBUS_TYPE_VARIANT) {
        dbus_message_iter_recurse(&all, &value);
        if (dbus_message_iter_get_arg_type(&value) == DBUS_TYPE_BOOLEAN) dbus_message_iter_get_basic(&value, &is);
    }
    settle(is ? DESKTOP : BUS);
}

// Fcitx uses the desktop's way wherever there is one. IBus mostly doesn't.
static void fcitx_answered(DBusMessage *answer, void *unused) { (void)unused, settle(yes(answer) ? DESKTOP : BUS); }

static void ibus_answered(DBusMessage *answer, void *portal) {
    // It may have come without the one that lets others in, which the bus can start then.
    if (portal && !yes(answer)) return ask_owned("org.freedesktop.IBus", ibus_answered, NULL);
    const char *sources = bloodcast_desktop() == DESKTOP_GNOME ? bloodcast_setting("sources") : NULL;
    // GNOME always has IBus running. Most people only ever use it for a layout, which needs nobody's help.
    if (!yes(answer) || (sources && strcmp(sources, "ibus"))) return settle(writes ? DESKTOP : NONE);
    if (!writes) return settle(BUS);
    if (bloodcast_desktop() != DESKTOP_KDE) return ask_owned("org.fcitx.Fcitx5", fcitx_answered, NULL);
    DBusMessage *m = dbus_message_new_method_call("org.kde.KWin", "/VirtualKeyboard", DBUS_INTERFACE_PROPERTIES, "Get");
    const char *of = "org.kde.kwin.VirtualKeyboard", *what = "available";
    if (m) dbus_message_append_args(m, DBUS_TYPE_STRING, &of, DBUS_TYPE_STRING, &what, DBUS_TYPE_INVALID);
    bloodcast_ask(bloodcast_bus(), m, 1000, kde_answered, NULL);
}

void bloodcast_method_find(void) {
    static bool asked;
    if (!asked && bloodcast_wl_places()) {
        struct zwp_text_input_manager_v3 *by = bloodcast_wl_bind(&zwp_text_input_manager_v3_interface, 1);
        if (by && bloodcast_wl_seat() && (writes = zwp_text_input_manager_v3_get_text_input(by, bloodcast_wl_seat()))) zwp_text_input_v3_add_listener(writes, &text_events, NULL);
    }
    asked = true;
    if (looks || context || asks || hangs) return;
    // GNOME knows IBus better than we do.
    if (!bloodcast_bus() || (writes && bloodcast_desktop() == DESKTOP_GNOME)) return settle(writes ? DESKTOP : NONE);
    looks = true;
    ask_owned(PORTAL, ibus_answered, (void *)PORTAL);
}

// --- For the windows

static void moved_on(void) {
    Window *now = window_in_use();
    if (in && in != now) {
        bloodcast_compose(in, "", 0, 0);
        if (way == BUS) leave_ibus();
        else if (way == DESKTOP) disable();
        in = NULL;
    }
    if (now && !in) {
        in = now;
        if (way == BUS) enter_ibus();
        else if (way == DESKTOP) enable();
    } else if (in && way == BUS && context) tell_ibus_where();
    else if (in && way == DESKTOP) {
        if (enabled) tell_desktop_where(false);
        else enable();
    }
    go_on();
}

void bloodcast_method_moved(void) {
    static bool had;
    bool has = bloodcast_any_focus();
    // One may have been started in the meantime.
    if (has && !had && way != BUS) bloodcast_method_find();
    had = has;
    moved_on();
}

void bloodcast_method_gone(Window *w) {
    for (int i = 0; i < key_count; i++) if (keys[i].w == w) keys[i].w = NULL;
    if (in != w) return;
    if (way == BUS) leave_ibus();
    else if (way == DESKTOP) disable();
    in = NULL;
}

bool bloodcast_method_busy(void) {
    for (int i = 0; i < key_count; i++) if (!keys[i].p.up) return true;
    return false;
}

bool bloodcast_method_writes(const Window *w) {
    return w && in == w && context && (key_count || bloodcast_now_ns() - took_at < 1000000000);
}

bool bloodcast_method_takes(Window *w, Keyboard *k, const Press *p) {
    bool may = in == w && ((looks && way == NOT_KNOWN) || asks || context);
    if (!may && !key_count) return false;
    if (key_count == sizeof keys / sizeof *keys) return false;
    keys[key_count++] = (Key){ .w = w, .k = k, .p = *p, .id = ++last_id, .now = may ? WAITS : FREE };
    go_on();
    return true;
}
