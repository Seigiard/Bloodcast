// Tells a screen reader such as Orca what is in our windows, over the bus that those have for themselves (AT-SPI). There
// is nothing of it as long as the desktop says that nobody reads the screen.
#include "access.h"

#define AT "org.a11y.atspi."
#define ROOT "/org/a11y/atspi/accessible/root"
#define EACH "/org/a11y/atspi/accessible/"
#define NOTHING "/org/a11y/atspi/null"
#define STATUS "org.a11y.Bus", "/org/a11y/bus"

enum { ROLE_CHECK_BOX = 7, ROLE_DIALOG = 16, ROLE_FRAME = 23, ROLE_LABEL = 29, ROLE_LIST = 31, ROLE_LIST_ITEM = 32, ROLE_PANEL = 39, ROLE_BUTTON = 43, ROLE_RADIO = 44, ROLE_SCROLL = 49, ROLE_SLIDER = 51, ROLE_APPLICATION = 75, ROLE_ENTRY = 79, ROLE_HEADING = 83 };
enum { IS_ACTIVE = 1, IS_CHECKED = 4, IS_EDITABLE = 7, IS_ENABLED = 8, IS_EXPANDABLE = 9, IS_EXPANDED = 10, IS_FOCUSABLE = 11, IS_FOCUSED = 12, IS_SELECTABLE = 22, IS_SELECTED = 23, IS_SENSITIVE = 24, IS_SHOWING = 25, IS_ONE_LINE = 26, IS_VISIBLE = 30, IS_CHECKABLE = 41, IS_READ_ONLY = 43 };

// One of our windows, or something in it, or with neither the app itself.
typedef struct { const Window *w; const Thing *t; } Spot;

static DBusConnection *to;
static char *desktop[2]; // the name and the path of what our app is in
static int32_t number;   // the desktop gives us one
static uint64_t told[17], in_front; // the windows it knows of, and which one it thinks has the keyboard
static char *saying;     // what is to be said once somebody listens

bool bloodcast_read_aloud(void) { return to; }
const char *bloodcast_reader_name(void) { return to ? dbus_bus_get_unique_name(to) : NULL; }

// --- What there is

static bool open_now(const Window *w) { return w->with && w->visible; }

static const Window *window_of(uint64_t handle) {
    for (Window **w = bloodcast_windows(); *w; w++) if ((*w)->handle == handle && open_now(*w)) return *w;
    return NULL;
}

typedef char Path[96];
static const char *path_to(uint64_t window, uint64_t thing, Path out) {
    if (thing) snprintf(out, sizeof(Path), EACH "w%llu_%llu", (unsigned long long)window, (unsigned long long)thing);
    else snprintf(out, sizeof(Path), EACH "w%llu", (unsigned long long)window);
    return out;
}
static const char *path_of(Spot s, Path out) { return s.w ? path_to(s.w->handle, s.t ? s.t->id : 0, out) : strcpy(out, ROOT); }

static bool spot_at(const char *path, Spot *out) {
    unsigned long long window, thing = 0;
    *out = (Spot){};
    if (!strcmp(path, ROOT)) return true;
    int n = sscanf(path, EACH "w%llu_%llu", &window, &thing);
    if (n < 1 || !(out->w = window_of(window))) return false;
    if (n == 2) out->t = bloodcast_thing(out->w, thing);
    return n == 1 || (out->t && !out->t->plain);
}

static Spot above(Spot s) { return s.t ? (Spot){ s.w, s.t->up ? &s.w->things[s.t->up - 1] : NULL } : (Spot){}; }

// What is in it, to free.
static Spot *inside(Spot s, size_t *n) {
    Spot *all = calloc((s.w ? s.w->thing_count : 16) + 1, sizeof *all);
    *n = 0;
    if (!all) abort();
    if (!s.w) for (Window **w = bloodcast_windows(); *w; w++) if (open_now(*w)) all[(*n)++] = (Spot){ *w, NULL };
    size_t up = s.t ? (size_t)(s.t - s.w->things) + 1 : 0;
    for (size_t i = 0; s.w && i < s.w->thing_count; i++) if (s.w->things[i].up == up && !s.w->things[i].plain) all[(*n)++] = (Spot){ s.w, &s.w->things[i] };
    return all;
}

static int32_t place_of(Spot s) {
    if (!s.w) return -1;
    size_t n;
    Spot *all = inside(above(s), &n);
    int32_t i = 0;
    while ((size_t)i < n && (all[i].w != s.w || all[i].t != s.t)) i++;
    free(all);
    return i;
}

static bool can_press(Spot s) { return s.t && (s.t->role == THING_BUTTON || s.t->role == THING_SWITCH || s.t->role == THING_ROW); }
static bool is_field(Spot s) { return s.t && s.t->role == THING_FIELD; }
// Blood has no word for these two. A slider is something to press that has a number, and of several choices each says
// whether it could be the one.
static bool is_slider(Spot s) { return s.t && s.t->role == THING_BUTTON && *s.t->value && !s.t->value[strspn(s.t->value, "0123456789")]; }
static bool is_choice(Spot s) { return s.t && s.t->role == THING_BUTTON && s.t->flags & THING_SELECTABLE; }

static uint32_t role_of(Spot s) {
    if (is_slider(s)) return ROLE_SLIDER;
    if (is_choice(s)) return ROLE_RADIO;

    static const uint32_t roles[] = { [THING_GROUP] = ROLE_PANEL, [THING_GRID] = ROLE_PANEL, [THING_SCROLL] = ROLE_SCROLL, [THING_LIST] = ROLE_LIST, [THING_ROW] = ROLE_LIST_ITEM, [THING_HEADING] = ROLE_HEADING, [THING_TEXT] = ROLE_LABEL,
        [THING_BUTTON] = ROLE_BUTTON, [THING_FIELD] = ROLE_ENTRY, [THING_SWITCH] = ROLE_CHECK_BOX, [THING_DIALOG] = ROLE_DIALOG, [THING_EMBED] = ROLE_PANEL };
    return !s.w ? ROLE_APPLICATION : !s.t ? ROLE_FRAME : s.t->role < sizeof roles / sizeof *roles ? roles[s.t->role] : ROLE_PANEL;
}

static const char *name_of(Spot s) { return !s.w ? "Bloodcast" : !s.t ? s.w->title : *s.t->label ? s.t->label : is_field(s) ? "" : s.t->value; }

static uint64_t states_of(Spot s) {
    #define BIT(state) (1ull << (state))
    if (!s.w) return BIT(IS_ENABLED) | BIT(IS_SENSITIVE);
    uint64_t all = BIT(IS_VISIBLE), usual = BIT(IS_ENABLED) | BIT(IS_SENSITIVE);
    if (!s.t) return all | usual | BIT(IS_SHOWING) | (s.w->focused ? BIT(IS_ACTIVE) : 0);
    uint32_t f = s.t->flags;
    Place box = bloodcast_thing_box(s.w, s.t);
    if (box.x < s.w->w_pt && box.y < s.w->h_pt && box.x + box.w > 0 && box.y + box.h > 0) all |= BIT(IS_SHOWING);
    if (!(f & THING_DISABLED)) all |= usual;
    if (is_field(s)) all |= BIT(IS_FOCUSABLE) | BIT(IS_ONE_LINE) | (f & THING_READ_ONLY ? BIT(IS_READ_ONLY) : BIT(IS_EDITABLE));
    if (can_press(s)) all |= BIT(IS_FOCUSABLE);
    if (s.w->focused && s.w->chosen == s.t->id) all |= BIT(IS_FOCUSED);
    if (s.t->role == THING_SWITCH || is_choice(s)) all |= BIT(IS_CHECKABLE);
    if (f & THING_CHECKED || (is_choice(s) && f & THING_SELECTED)) all |= BIT(IS_CHECKED);
    if (f & THING_EXPANDED) all |= BIT(IS_EXPANDABLE) | BIT(IS_EXPANDED);
    if (f & (THING_SELECTED | THING_SELECTABLE)) all |= BIT(IS_SELECTABLE);
    if (f & THING_SELECTED) all |= BIT(IS_SELECTED);
    return all;
}

typedef struct { int32_t x, y, w, h; } Pixels;

// `from` is what the place is counted from: the screen, the window, or the one it is in. Wayland tells no app where on
// the screen it is.
static Pixels pixels_of(Spot s, uint32_t from) {
    if (!s.w) return (Pixels){};
    bool on_x = s.w->with == &bloodcast_x11;
    float by = on_x ? s.w->scale : 1.0f;
    Place box = s.t ? bloodcast_thing_box(s.w, s.t) : (Place){ 0, 0, s.w->w_pt, s.w->h_pt };
    if (from == 0 && on_x) box.x += s.w->x, box.y += s.w->y;
    else if (from == 2 && s.t && s.t->up) {
        Place in = bloodcast_thing_box(s.w, above(s).t);
        box.x -= in.x, box.y -= in.y;
    }
    return (Pixels){ (int32_t)(box.x * by), (int32_t)(box.y * by), (int32_t)(box.w * by + 0.5f), (int32_t)(box.h * by + 0.5f) };
}

// --- What is written in a field, which is counted in characters

static size_t bytes_of(const char *text, int32_t characters) {
    size_t at = 0;
    for (int32_t i = 0; i < characters && text[at]; i++) for (at++; (text[at] & 0xC0) == 0x80;) at++;
    return at;
}

static int32_t characters_of(const char *text, size_t bytes) {
    int32_t n = 0;
    for (size_t i = 0; i < bytes && text[i]; i++) n += (text[i] & 0xC0) != 0x80;
    return n;
}

// Blood counts as a Mac does, where what lies beyond the first 65536 characters is two.
static int32_t from_mac(const char *text, uint32_t at) {
    int32_t n = 0;
    for (; at && *text; text++) if ((*text & 0xC0) != 0x80) at -= (*text & 0xF8) == 0xF0 && at > 1 ? 2 : 1, n++;
    return n;
}

static void caret_of(Spot s, int32_t *from, int32_t *end) {
    bool here = s.w->chosen == s.t->id && s.w->ime.active;
    *from = here ? from_mac(s.t->value, s.w->ime.sel_start) : 0;
    *end = here ? from_mac(s.t->value, s.w->ime.sel_end) : 0;
}

// The character, the word with the space after it, or all of the line around `at`.
static char *part(const char *text, int32_t at, bool character, bool word, int32_t *from, int32_t *end) {
    int32_t all = characters_of(text, strlen(text));
    *from = 0, *end = all;
    if (at < 0 || at > all) at = all;
    if (character) *from = at, *end = at < all ? at + 1 : at;
    else if (word) {
        int32_t start = 0;
        for (int32_t i = 1; i <= all; i++) {
            bool begins = i == all || (text[bytes_of(text, i - 1)] == ' ' && text[bytes_of(text, i)] != ' ');
            if (!begins) continue;
            if (i > at || i == all) { *from = start, *end = i; break; }
            start = i;
        }
    }
    size_t first = bytes_of(text, *from);
    return strndup(text + first, bytes_of(text, *end) - first);
}

// --- Messages

typedef DBusMessageIter Iter;
static void put(Iter *out, int type, const void *value) { dbus_message_iter_append_basic(out, type, value); }
static void put_text(Iter *out, const char *text) { put(out, DBUS_TYPE_STRING, &(const char *){ text ? text : "" }); }
static void put_number(Iter *out, int32_t v) { put(out, DBUS_TYPE_INT32, &v); }
static void put_yes(Iter *out, bool yes) { put(out, DBUS_TYPE_BOOLEAN, &(dbus_bool_t){ yes }); }

static void put_other(Iter *out, const char *who, const char *path) {
    Iter both;
    dbus_message_iter_open_container(out, DBUS_TYPE_STRUCT, NULL, &both);
    put_text(&both, who);
    put(&both, DBUS_TYPE_OBJECT_PATH, &path);
    dbus_message_iter_close_container(out, &both);
}
static void put_spot(Iter *out, Spot s) {
    Path path;
    put_other(out, dbus_bus_get_unique_name(to), path_of(s, path));
}

static void put_words(Iter *out, const char *const (*words)[2]) {
    Iter all, pair;
    dbus_message_iter_open_container(out, DBUS_TYPE_ARRAY, "{ss}", &all);
    for (; words && (*words)[0]; words++) {
        dbus_message_iter_open_container(&all, DBUS_TYPE_DICT_ENTRY, NULL, &pair);
        put_text(&pair, (*words)[0]);
        put_text(&pair, (*words)[1]);
        dbus_message_iter_close_container(&all, &pair);
    }
    dbus_message_iter_close_container(out, &all);
}

// Tells that something happened to `path`: what, a word and two numbers about it, and a text or one of ours.
static void tell_of(const char *path, const char *kind, const char *what, const char *word, int32_t a, int32_t b, const char *text, const char *other) {
    char name[48];
    snprintf(name, sizeof name, AT "Event.%s", kind);
    DBusMessage *m = dbus_message_new_signal(path, name, what);
    Iter all, any;
    dbus_message_iter_init_append(m, &all);
    put_text(&all, word);
    put_number(&all, a);
    put_number(&all, b);
    dbus_message_iter_open_container(&all, DBUS_TYPE_VARIANT, other ? "(so)" : "s", &any);
    if (other) put_other(&any, dbus_bus_get_unique_name(to), other);
    else put_text(&any, text);
    dbus_message_iter_close_container(&all, &any);
    dbus_message_iter_open_container(&all, DBUS_TYPE_ARRAY, "{sv}", &any);
    dbus_message_iter_close_container(&all, &any);
    dbus_connection_send(to, m, NULL);
    dbus_message_unref(m);
}

static void tell_state(const char *path, const char *state, bool on) { tell_of(path, "Object", "StateChanged", state, on, 0, "", NULL); }

// --- What it asks

static bool put_property(Spot s, const char *of, const char *name, Iter *out) {
    Iter any;
    #define IS(interface, property) (!strcmp(of, AT interface) && !strcmp(name, property))
    #define PUT(type, how) do { dbus_message_iter_open_container(out, DBUS_TYPE_VARIANT, type, &any); how; dbus_message_iter_close_container(out, &any); return true; } while (0)
    if (IS("Accessible", "Name")) PUT("s", put_text(&any, name_of(s)));
    if (IS("Accessible", "Description")) PUT("s", put_text(&any, s.t && !is_field(s) && !is_slider(s) && *s.t->label && strcmp(s.t->label, s.t->value) ? s.t->value : ""));
    if (IS("Accessible", "Locale") || IS("Accessible", "AccessibleId") || IS("Accessible", "HelpText")) PUT("s", put_text(&any, *name == 'L' ? "en_US" : ""));
    if (IS("Accessible", "Parent")) {
        if (s.w) PUT("(so)", put_spot(&any, above(s)));
        PUT("(so)", put_other(&any, desktop[0], desktop[1] ? desktop[1] : NOTHING));
    }
    if (IS("Accessible", "ChildCount")) {
        size_t n;
        free(inside(s, &n));
        PUT("i", put_number(&any, (int32_t)n));
    }
    if (!s.w && (IS("Application", "ToolkitName") || IS("Application", "Version") || IS("Application", "ToolkitVersion") || IS("Application", "AtspiVersion"))) PUT("s", put_text(&any, *name == 'A' ? "2.1" : *name == 'T' && name[7] == 'N' ? "Blood" : ""));
    if (!s.w && IS("Application", "Id")) PUT("i", put_number(&any, number));
    if (can_press(s) && IS("Action", "NActions")) PUT("i", put_number(&any, 1));
    if (is_slider(s) && IS("Value", "Text")) PUT("s", put_text(&any, s.t->value));
    if (is_slider(s) && !strcmp(of, AT "Value")) PUT("d", put(&any, DBUS_TYPE_DOUBLE, &(double){ *name == 'C' ? atof(s.t->value) : !strcmp(name, "MaximumValue") ? 100 : !strcmp(name, "MinimumIncrement") ? 1 : 0 }));
    if (is_field(s) && IS("Text", "CharacterCount")) PUT("i", put_number(&any, characters_of(s.t->value, SIZE_MAX)));
    if (is_field(s) && IS("Text", "CaretOffset")) {
        int32_t from, end;
        caret_of(s, &from, &end);
        PUT("i", put_number(&any, end));
    }
    return false;
    #undef PUT
    #undef IS
}

static bool about_object(DBusMessage *m, Spot s, Iter *in, Iter *out) {
    const char *what = dbus_message_get_member(m);
    Iter list;
    if (!strcmp(what, "GetChildren") || !strcmp(what, "GetChildAtIndex")) {
        size_t n;
        Spot *all = inside(s, &n);
        if (!what[11]) {
            dbus_message_iter_open_container(out, DBUS_TYPE_ARRAY, "(so)", &list);
            for (size_t i = 0; i < n; i++) put_spot(&list, all[i]);
            dbus_message_iter_close_container(out, &list);
        } else {
            int32_t i = -1;
            dbus_message_iter_get_basic(in, &i);
            if (i >= 0 && (size_t)i < n) put_spot(out, all[i]);
            else put_other(out, "", NOTHING);
        }
        free(all);
    } else if (!strcmp(what, "GetIndexInParent")) put_number(out, place_of(s));
    else if (!strcmp(what, "GetRole")) put(out, DBUS_TYPE_UINT32, &(uint32_t){ role_of(s) });
    else if (!strcmp(what, "GetRoleName") || !strcmp(what, "GetLocalizedRoleName")) {
        uint32_t role = role_of(s);
        const struct { uint32_t role; const char *name; } names[] = { { ROLE_CHECK_BOX, "check box" }, { ROLE_DIALOG, "dialog" }, { ROLE_FRAME, "frame" }, { ROLE_LABEL, "label" }, { ROLE_LIST, "list" }, { ROLE_LIST_ITEM, "list item" },
            { ROLE_BUTTON, "push button" }, { ROLE_RADIO, "radio button" }, { ROLE_SLIDER, "slider" }, { ROLE_SCROLL, "scroll pane" }, { ROLE_APPLICATION, "application" }, { ROLE_ENTRY, "entry" }, { ROLE_HEADING, "heading" }, { role, "panel" } };
        size_t i = 0;
        while (names[i].role != role) i++;
        put_text(out, names[i].name);
    } else if (!strcmp(what, "GetState")) {
        uint64_t all = states_of(s);
        dbus_message_iter_open_container(out, DBUS_TYPE_ARRAY, "u", &list);
        put(&list, DBUS_TYPE_UINT32, &(uint32_t){ (uint32_t)all });
        put(&list, DBUS_TYPE_UINT32, &(uint32_t){ (uint32_t)(all >> 32) });
        dbus_message_iter_close_container(out, &list);
    } else if (!strcmp(what, "GetRelationSet")) {
        dbus_message_iter_open_container(out, DBUS_TYPE_ARRAY, "(ua(so))", &list);
        dbus_message_iter_close_container(out, &list);
    } else if (!strcmp(what, "GetAttributes")) {
        char row[16], of[16];
        snprintf(row, sizeof row, "%u", s.t ? s.t->row : 0);
        snprintf(of, sizeof of, "%u", s.t ? s.t->of : 0);
        const char *words[][2] = { { "toolkit", "Blood" }, { s.t && s.t->row ? "posinset" : NULL, row }, { "setsize", of }, {} };
        put_words(out, words);
    } else if (!strcmp(what, "GetApplication")) put_spot(out, (Spot){});
    else if (!strcmp(what, "GetInterfaces")) {
        const char *all[] = { AT "Accessible", s.w ? AT "Component" : AT "Application", can_press(s) ? AT "Action" : is_field(s) ? AT "Text" : NULL, is_slider(s) ? AT "Value" : NULL };
        dbus_message_iter_open_container(out, DBUS_TYPE_ARRAY, "s", &list);
        for (int i = 0; i < 4; i++) if (all[i]) put_text(&list, all[i]);
        dbus_message_iter_close_container(out, &list);
    } else return false;
    return true;
}

static bool within(Pixels p, int32_t x, int32_t y) { return x >= p.x && y >= p.y && x < p.x + p.w && y < p.y + p.h; }

static void ask_blood(Spot s, uint32_t what) {
    for (Window **w = bloodcast_windows(); *w; w++) if (*w == s.w) bloodcast_push(*w, (HostEvent){ .kind = EV_A11Y_ACTION, .mods = what, .a = (int32_t)(uint32_t)s.t->id, .b = (int32_t)(uint32_t)(s.t->id >> 32) });
}

static bool about_place(DBusMessage *m, Spot s, Iter *in, Iter *out) {
    const char *what = dbus_message_get_member(m);
    int32_t x = 0, y = 0;
    uint32_t from = 0;
    if (dbus_message_has_signature(m, "iiu")) {
        dbus_message_iter_get_basic(in, &x);
        dbus_message_iter_next(in);
        dbus_message_iter_get_basic(in, &y);
        dbus_message_iter_next(in);
    }
    if (dbus_message_iter_get_arg_type(in) == DBUS_TYPE_UINT32) dbus_message_iter_get_basic(in, &from);
    Pixels p = pixels_of(s, from);
    if (!strcmp(what, "GetExtents")) {
        Iter four;
        dbus_message_iter_open_container(out, DBUS_TYPE_STRUCT, NULL, &four);
        put_number(&four, p.x), put_number(&four, p.y), put_number(&four, p.w), put_number(&four, p.h);
        dbus_message_iter_close_container(out, &four);
    } else if (!strcmp(what, "GetPosition")) put_number(out, p.x), put_number(out, p.y);
    else if (!strcmp(what, "GetSize")) put_number(out, p.w), put_number(out, p.h);
    else if (!strcmp(what, "Contains")) put_yes(out, within(p, x, y));
    else if (!strcmp(what, "GetAccessibleAtPoint")) {
        // The last one that is there is the innermost.
        Spot found = within(p, x, y) ? s : (Spot){};
        for (size_t i = 0; found.w && i < s.w->thing_count; i++) {
            Spot one = { s.w, &s.w->things[i] };
            if (!one.t->plain && states_of(one) >> IS_SHOWING & 1 && within(pixels_of(one, from), x, y)) found = one;
        }
        if (found.w) put_spot(out, found);
        else put_other(out, "", NOTHING);
    } else if (!strcmp(what, "GetLayer")) put(out, DBUS_TYPE_UINT32, &(uint32_t){ s.t ? 3 : 7 });
    else if (!strcmp(what, "GetMDIZOrder")) put(out, DBUS_TYPE_INT16, &(int16_t){ 0 });
    else if (!strcmp(what, "GetAlpha")) put(out, DBUS_TYPE_DOUBLE, &(double){ 1 });
    else if (!strcmp(what, "GrabFocus")) {
        bool can = s.t && states_of(s) >> IS_FOCUSABLE & 1;
        if (can) ask_blood(s, THING_TAKE_KEYS);
        put_yes(out, can);
    } else return false;
    return true;
}

static bool about_action(DBusMessage *m, Spot s, Iter *out) {
    const char *what = dbus_message_get_member(m);
    if (!strcmp(what, "DoAction")) {
        bool can = !(s.t->flags & THING_DISABLED);
        if (can) ask_blood(s, THING_PRESS);
        put_yes(out, can);
    } else if (!strcmp(what, "GetName")) put_text(out, "click");
    else if (!strcmp(what, "GetLocalizedName")) put_text(out, "Click");
    else if (!strcmp(what, "GetDescription") || !strcmp(what, "GetKeyBinding")) put_text(out, "");
    else if (!strcmp(what, "GetActions")) {
        Iter all, one;
        dbus_message_iter_open_container(out, DBUS_TYPE_ARRAY, "(sss)", &all);
        dbus_message_iter_open_container(&all, DBUS_TYPE_STRUCT, NULL, &one);
        put_text(&one, "click"), put_text(&one, ""), put_text(&one, "");
        dbus_message_iter_close_container(&all, &one);
        dbus_message_iter_close_container(out, &all);
    } else return false;
    return true;
}

static bool about_text(DBusMessage *m, Spot s, Iter *in, Iter *out) {
    const char *what = dbus_message_get_member(m), *text = s.t->value;
    int32_t a = 0, b = 0, from, end, all = characters_of(text, SIZE_MAX);
    uint32_t kind = 0;
    if (dbus_message_iter_get_arg_type(in) == DBUS_TYPE_INT32) {
        dbus_message_iter_get_basic(in, &a);
        dbus_message_iter_next(in);
        if (dbus_message_iter_get_arg_type(in) == DBUS_TYPE_INT32) dbus_message_iter_get_basic(in, &b);
        else if (dbus_message_iter_get_arg_type(in) == DBUS_TYPE_UINT32) dbus_message_iter_get_basic(in, &kind);
    }
    if (!strcmp(what, "GetText")) {
        if (b < 0 || b > all) b = all;
        size_t first = bytes_of(text, a), last = bytes_of(text, b);
        char *cut = strndup(text + first, last > first ? last - first : 0);
        put_text(out, cut);
        free(cut);
    } else if (!strcmp(what, "GetStringAtOffset") || !strcmp(what, "GetTextAtOffset") || !strcmp(what, "GetTextBeforeOffset") || !strcmp(what, "GetTextAfterOffset")) {
        // The kinds are numbered in two ways: characters and words are 0 and 1, or 0 to 2.
        bool word = kind == 1 || (kind == 2 && what[3] == 'T');
        char *cut = part(text, a, !kind, word, &from, &end);
        bool before = what[7] == 'B', none = before ? from == 0 : what[7] == 'A' && what[8] == 'f' && end >= all;
        if (none) free(cut), cut = strdup(""), from = end = 0;
        else if (before || what[8] == 'f') free(cut), cut = part(text, before ? from - 1 : end, !kind, word, &from, &end);
        put_text(out, cut);
        put_number(out, from);
        put_number(out, end);
        free(cut);
    } else if (!strcmp(what, "GetCharacterAtOffset")) {
        const uint8_t *c = (const uint8_t *)text + bytes_of(text, a);
        int more = *c < 0xC0 ? 0 : *c < 0xE0 ? 1 : *c < 0xF0 ? 2 : 3;
        int32_t v = more ? *c & 0x3F >> more : *c;
        for (int i = 1; i <= more; i++) v = v << 6 | (c[i] & 0x3F);
        put_number(out, v);
    } else if (!strcmp(what, "GetNSelections") || !strcmp(what, "GetSelection")) {
        caret_of(s, &from, &end);
        if (what[6] == 'e') put_number(out, from), put_number(out, end);
        else put_number(out, from != end);
    } else if (!strcmp(what, "GetAttributes") || !strcmp(what, "GetAttributeRun")) put_words(out, NULL), put_number(out, 0), put_number(out, all);
    else if (!strcmp(what, "GetDefaultAttributes") || !strcmp(what, "GetDefaultAttributeSet")) put_words(out, NULL);
    else if (!strcmp(what, "GetCharacterExtents") || !strcmp(what, "GetRangeExtents")) {
        // Only the place to write in is known. That is where a magnifier wants to be.
        while (dbus_message_iter_get_arg_type(in) != DBUS_TYPE_UINT32 && dbus_message_iter_next(in)) {}
        if (dbus_message_iter_get_arg_type(in) == DBUS_TYPE_UINT32) dbus_message_iter_get_basic(in, &kind);
        Pixels box = pixels_of(s, kind), window = pixels_of((Spot){ s.w, NULL }, kind);
        caret_of(s, &from, &end);
        float by = s.w->with == &bloodcast_x11 ? s.w->scale : 1.0f;
        if (what[3] == 'C' && a == end && s.w->ime.active) box = (Pixels){ window.x + (int32_t)(s.w->ime.x * by), window.y + (int32_t)(s.w->ime.y * by), (int32_t)(s.w->ime.w * by) + 1, (int32_t)(s.w->ime.h * by) };
        put_number(out, box.x), put_number(out, box.y), put_number(out, box.w), put_number(out, box.h);
    } else if (!strcmp(what, "GetOffsetAtPoint")) put_number(out, -1);
    else if (!strcmp(what, "SetCaretOffset") || !strcmp(what, "AddSelection") || !strcmp(what, "RemoveSelection") || !strcmp(what, "SetSelection") || !strncmp(what, "ScrollSubstring", 15)) put_yes(out, false);
    else return false;
    return true;
}

static bool about_properties(DBusMessage *m, Spot s, Iter *in, Iter *out) {
    const char *what = dbus_message_get_member(m), *of, *name;
    if (dbus_message_iter_get_arg_type(in) != DBUS_TYPE_STRING) return false;
    dbus_message_iter_get_basic(in, &of);
    if (!strcmp(what, "GetAll")) {
        static const char *const names[] = { "Name", "Description", "Locale", "AccessibleId", "HelpText", "Parent", "ChildCount", "ToolkitName", "Version", "ToolkitVersion", "AtspiVersion", "Id", "NActions", "MinimumValue", "MaximumValue", "MinimumIncrement", "CurrentValue", "Text", "CharacterCount", "CaretOffset" };
        Iter all, pair;
        dbus_message_iter_open_container(out, DBUS_TYPE_ARRAY, "{sv}", &all);
        for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
            dbus_message_iter_open_container(&all, DBUS_TYPE_DICT_ENTRY, NULL, &pair);
            put_text(&pair, names[i]);
            if (put_property(s, of, names[i], &pair)) dbus_message_iter_close_container(&all, &pair);
            else dbus_message_iter_abandon_container(&all, &pair);
        }
        dbus_message_iter_close_container(out, &all);
        return true;
    }
    if (!dbus_message_iter_next(in) || dbus_message_iter_get_arg_type(in) != DBUS_TYPE_STRING) return false;
    dbus_message_iter_get_basic(in, &name);
    if (!strcmp(what, "Get")) return put_property(s, of, name, out);
    Iter any;
    if (strcmp(what, "Set") || strcmp(name, "Id") || !dbus_message_iter_next(in) || dbus_message_iter_get_arg_type(in) != DBUS_TYPE_VARIANT) return false;
    dbus_message_iter_recurse(in, &any);
    if (dbus_message_iter_get_arg_type(&any) == DBUS_TYPE_INT32) dbus_message_iter_get_basic(&any, &number);
    return true;
}

static DBusHandlerResult asked(DBusConnection *bus, DBusMessage *m, void *unused) {
    (void)unused;
    const char *path = dbus_message_get_path(m), *of = dbus_message_get_interface(m);
    if (dbus_message_get_type(m) != DBUS_MESSAGE_TYPE_METHOD_CALL || !of) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    DBusMessage *answer = dbus_message_new_method_return(m);
    Iter in, out;
    Spot s;
    bool ok = false;
    dbus_message_iter_init(m, &in);
    dbus_message_iter_init_append(answer, &out);
    if (!strcmp(of, AT "Cache") && dbus_message_has_member(m, "GetItems")) {
        // It asks for each as it needs it.
        Iter none;
        dbus_message_iter_open_container(&out, DBUS_TYPE_ARRAY, "((so)(so)(so)iiassusau)", &none);
        dbus_message_iter_close_container(&out, &none);
        ok = true;
    } else if (!spot_at(path, &s)) ok = false;
    else if (!strcmp(of, DBUS_INTERFACE_PROPERTIES)) ok = about_properties(m, s, &in, &out);
    else if (!strcmp(of, AT "Accessible")) ok = about_object(m, s, &in, &out);
    else if (!strcmp(of, AT "Component") && s.w) ok = about_place(m, s, &in, &out);
    else if (!strcmp(of, AT "Action") && can_press(s)) ok = about_action(m, s, &out);
    else if (!strcmp(of, AT "Text") && is_field(s)) ok = about_text(m, s, &in, &out);
    else if (!strcmp(of, AT "Application") && !s.w && dbus_message_has_member(m, "GetLocale")) ok = true, put_text(&out, "en_US");
    if (ok) dbus_connection_send(bus, answer, NULL);
    dbus_message_unref(answer);
    if (ok) return DBUS_HANDLER_RESULT_HANDLED;
    DBusMessage *no = dbus_message_new_error(m, DBUS_ERROR_UNKNOWN_OBJECT, "There is no such thing");
    dbus_connection_send(bus, no, NULL);
    dbus_message_unref(no);
    return DBUS_HANDLER_RESULT_HANDLED;
}

// --- What it is told

static void say_now(void) {
    Path path;
    if (!saying) return;
    // 1 is for what can wait until the rest is said.
    tell_of(path_to(in_front, 0, path), "Object", "Announcement", "", 1, 0, saying, NULL);
    free(saying);
    saying = NULL;
}

void bloodcast_announce(const uint8_t *text, size_t len) {
    free(saying);
    saying = bloodcast_text_of(text, len);
    // First the window that comes with it.
    if (to && in_front) say_now();
}

static bool knows(uint64_t window) {
    for (int i = 0; i < 17; i++) if (window && told[i] == window) return true;
    return false;
}

static void tell_focus(const Window *w, uint64_t thing, bool on) {
    Path path;
    if (thing) tell_state(path_to(w->handle, thing, path), "focused", on);
}

void bloodcast_reader_windows(void) {
    if (!to) return;
    Path path;
    const Window *front = NULL;
    for (Window **w = bloodcast_windows(); *w; w++) if (open_now(*w) && (*w)->focused) front = *w;
    if (in_front && (!front || front->handle != in_front)) {
        path_to(in_front, 0, path);
        in_front = 0;
        tell_of(path, "Window", "Deactivate", "", 0, 0, "", NULL);
        tell_state(path, "active", false);
    }
    for (int i = 0; i < 17; i++) {
        if (!told[i] || window_of(told[i])) continue;
        path_to(told[i], 0, path);
        told[i] = 0;
        tell_of(path, "Window", "Destroy", "", 0, 0, "", NULL);
        tell_of(ROOT, "Object", "ChildrenChanged", "remove", 0, 0, NULL, path);
    }
    for (Window **w = bloodcast_windows(); *w; w++) {
        if (!open_now(*w) || knows((*w)->handle)) continue;
        for (int i = 0; i < 17; i++) if (!told[i]) { told[i] = (*w)->handle; break; }
        path_to((*w)->handle, 0, path);
        tell_of(ROOT, "Object", "ChildrenChanged", "add", place_of((Spot){ *w, NULL }), 0, NULL, path);
        tell_of(path, "Window", "Create", "", 0, 0, (*w)->title, NULL);
    }
    if (front && !in_front) {
        in_front = front->handle;
        path_to(in_front, 0, path);
        tell_of(path, "Window", "Activate", "", 0, 0, front->title, NULL);
        tell_state(path, "active", true);
        tell_focus(front, front->chosen, true);
    }
    if (in_front) say_now();
}

static size_t those_in(const Thing *things, size_t count, size_t up, uint64_t *out) {
    size_t n = 0;
    for (size_t i = 0; i < count; i++) if (things[i].up == up && !things[i].plain) out[n++] = things[i].id;
    return n;
}

// What came into one that was there before, and what left it.
static void tell_inside(const Window *w, const Thing *before, size_t count, size_t was_up, size_t is_up) {
    uint64_t *was = calloc(count + w->thing_count + 1, sizeof *was), *is = was + count;
    if (!was) abort();
    size_t old = those_in(before, count, was_up, was), now = those_in(w->things, w->thing_count, is_up, is), same = 0, end = 0;
    while (same < old && same < now && was[same] == is[same]) same++;
    while (end < old - same && end < now - same && was[old - 1 - end] == is[now - 1 - end]) end++;
    Path path, other;
    path_to(w->handle, is_up ? w->things[is_up - 1].id : 0, path);
    for (size_t i = old - end; i-- > same;) tell_of(path, "Object", "ChildrenChanged", "remove", (int32_t)i, 0, NULL, path_to(w->handle, was[i], other));
    for (size_t i = same; i < now - end; i++) tell_of(path, "Object", "ChildrenChanged", "add", (int32_t)i, 0, NULL, path_to(w->handle, is[i], other));
    free(was);
}

static void tell_text(const char *path, const char *was, const char *is) {
    size_t same = 0, old = strlen(was), now = strlen(is), end = 0;
    while (was[same] && was[same] == is[same]) same++;
    while (same && ((is[same] & 0xC0) == 0x80 || (was[same] & 0xC0) == 0x80)) same--;
    while (end < old - same && end < now - same && was[old - 1 - end] == is[now - 1 - end]) end++;
    while (end && (is[now - end] & 0xC0) == 0x80) end--;
    int32_t at = characters_of(is, same);
    char *gone = strndup(was + same, old - same - end), *came = strndup(is + same, now - same - end);
    if (*gone) tell_of(path, "Object", "TextChanged", "delete", at, characters_of(gone, SIZE_MAX), gone, NULL);
    if (*came) tell_of(path, "Object", "TextChanged", "insert", at, characters_of(came, SIZE_MAX), came, NULL);
    free(gone);
    free(came);
}

void bloodcast_reader_changed(Window *w, const Thing *before, size_t count, uint64_t chosen) {
    if (!knows(w->handle)) return;
    tell_inside(w, before, count, 0, 0);
    size_t from = 0;
    for (size_t i = 0; i < w->thing_count; i++) {
        const Thing *t = &w->things[i], *was = NULL;
        // Mostly they are in the order they were in.
        for (size_t k = 0; k < count && !was; k++) if (before[(from + k) % count].id == t->id) was = &before[(from + k) % count];
        if (!was) continue;
        from = (size_t)(was - before) + 1;
        if (t->plain || was->plain) continue;
        Path path;
        path_to(w->handle, t->id, path);
        tell_inside(w, before, count, from, i + 1);
        if (strcmp(was->label, t->label)) tell_of(path, "Object", "PropertyChange", "accessible-name", 0, 0, t->label, NULL);
        if (t->role == THING_FIELD) tell_text(path, was->value, t->value);
        else if (strcmp(was->value, t->value)) tell_of(path, "Object", "PropertyChange", is_slider((Spot){ w, t }) ? "accessible-value" : "accessible-description", 0, 0, t->value, NULL);
        uint32_t other = was->flags ^ t->flags;
        if (other & THING_CHECKED) tell_state(path, "checked", t->flags & THING_CHECKED);
        if (other & THING_EXPANDED) tell_state(path, "expanded", t->flags & THING_EXPANDED);
        if (other & THING_SELECTED) tell_state(path, is_choice((Spot){ w, t }) ? "checked" : "selected", t->flags & THING_SELECTED);
        if (other & THING_DISABLED) tell_state(path, "enabled", !(t->flags & THING_DISABLED)), tell_state(path, "sensitive", !(t->flags & THING_DISABLED));
    }
    if (w->handle == in_front && w->chosen != chosen) {
        tell_focus(w, chosen, false);
        tell_focus(w, w->chosen, true);
    }
}

static unsigned caret_timer;

static void caret_moved(void *unused) {
    (void)unused;
    caret_timer = 0;
    const Window *w = in_front ? window_of(in_front) : NULL;
    const Thing *t = to && w ? bloodcast_thing(w, w->chosen) : NULL;
    if (!t || t->role != THING_FIELD) return;
    Path path;
    int32_t from, end;
    caret_of((Spot){ w, t }, &from, &end);
    tell_of(path_to(w->handle, t->id, path), "Object", "TextCaretMoved", "", end, 0, "", NULL);
    if (from != end) tell_of(path, "Object", "TextSelectionChanged", "", 0, 0, "", NULL);
}

void bloodcast_reader_caret(Window *w) {
    if (!to || w->handle != in_front) return;
    // What was written comes a moment later, and it should be told first.
    if (!caret_timer) caret_timer = bloodcast_after(1, caret_moved, NULL);
}

// --- Whether there is one

static void end(void) {
    if (!to) return;
    DBusConnection *was = to;
    to = NULL;
    memset(told, 0, sizeof told);
    in_front = 0;
    bloodcast_part_bus(was);
}

static void end_later(void *unused) { (void)unused, end(); }

static DBusHandlerResult ended(DBusConnection *bus, DBusMessage *m, void *unused) {
    (void)unused;
    if (bus == to && dbus_message_is_signal(m, DBUS_INTERFACE_LOCAL, "Disconnected")) bloodcast_after(1, end_later, NULL);
    return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
}

static void embedded(DBusMessage *answer, void *unused) {
    (void)unused;
    Iter all, both;
    const char *who, *path;
    if (!answer || !to || !dbus_message_has_signature(answer, "(so)")) return;
    dbus_message_iter_init(answer, &all);
    dbus_message_iter_recurse(&all, &both);
    dbus_message_iter_get_basic(&both, &who);
    dbus_message_iter_next(&both);
    dbus_message_iter_get_basic(&both, &path);
    free(desktop[0]), free(desktop[1]);
    desktop[0] = strdup(who), desktop[1] = strdup(path);
    bloodcast_reader_windows();
}

static bool asked_where;

static void begin(DBusMessage *answer, void *unused) {
    (void)unused;
    static const DBusObjectPathVTable all = { .message_function = asked };
    const char *address;
    asked_where = false;
    if (to || !answer || !dbus_message_get_args(answer, NULL, DBUS_TYPE_STRING, &address, DBUS_TYPE_INVALID)) return;
    DBusConnection *bus = dbus_connection_open_private(address, NULL);
    if (!bus) return;
    if (!dbus_bus_register(bus, NULL)) {
        dbus_connection_close(bus);
        dbus_connection_unref(bus);
        return;
    }
    bloodcast_join_bus(to = bus);
    dbus_connection_add_filter(bus, ended, NULL, NULL);
    dbus_connection_register_fallback(bus, "/org/a11y/atspi", &all, NULL);
    DBusMessage *call = dbus_message_new_method_call(AT "Registry", ROOT, AT "Socket", "Embed");
    Iter out;
    dbus_message_iter_init_append(call, &out);
    put_spot(&out, (Spot){});
    bloodcast_ask(bus, call, 5000, embedded, NULL);
}

static void take_status(Iter *pairs) {
    static bool on[2];
    for (; dbus_message_iter_get_arg_type(pairs) == DBUS_TYPE_DICT_ENTRY; dbus_message_iter_next(pairs)) {
        Iter pair, value;
        const char *name;
        dbus_message_iter_recurse(pairs, &pair);
        dbus_message_iter_get_basic(&pair, &name);
        dbus_message_iter_next(&pair);
        dbus_message_iter_recurse(&pair, &value);
        dbus_bool_t yes = false;
        if (dbus_message_iter_get_arg_type(&value) == DBUS_TYPE_BOOLEAN) dbus_message_iter_get_basic(&value, &yes);
        if (!strcmp(name, "IsEnabled")) on[0] = yes;
        else if (!strcmp(name, "ScreenReaderEnabled")) on[1] = yes;
    }
    if (!on[0] && !on[1]) return end();
    if (to || asked_where) return;
    asked_where = true;
    bloodcast_ask(bloodcast_bus(), dbus_message_new_method_call(STATUS, "org.a11y.Bus", "GetAddress"), 5000, begin, NULL);
}

static void status_came(DBusMessage *answer, void *unused) {
    (void)unused;
    Iter all, pairs;
    if (!answer || !dbus_message_has_signature(answer, "a{sv}")) return;
    dbus_message_iter_init(answer, &all);
    dbus_message_iter_recurse(&all, &pairs);
    take_status(&pairs);
}

static DBusHandlerResult heard(DBusConnection *bus, DBusMessage *m, void *unused) {
    (void)bus, (void)unused;
    Iter all, pairs;
    const char *of;
    if (!dbus_message_is_signal(m, DBUS_INTERFACE_PROPERTIES, "PropertiesChanged") || !dbus_message_has_path(m, "/org/a11y/bus") || !dbus_message_has_signature(m, "sa{sv}as")) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    dbus_message_iter_init(m, &all);
    dbus_message_iter_get_basic(&all, &of);
    dbus_message_iter_next(&all);
    dbus_message_iter_recurse(&all, &pairs);
    if (!strcmp(of, "org.a11y.Status")) take_status(&pairs);
    return DBUS_HANDLER_RESULT_HANDLED;
}

void bloodcast_reader_find(void) {
    DBusConnection *bus = bloodcast_bus();
    if (!bus) return;
    dbus_bus_add_match(bus, "type='signal',path='/org/a11y/bus',interface='org.freedesktop.DBus.Properties',member='PropertiesChanged'", NULL);
    dbus_connection_add_filter(bus, heard, NULL, NULL);
    DBusMessage *call = dbus_message_new_method_call(STATUS, DBUS_INTERFACE_PROPERTIES, "GetAll");
    const char *of = "org.a11y.Status";
    dbus_message_append_args(call, DBUS_TYPE_STRING, &of, DBUS_TYPE_INVALID);
    // One that is not there is not started for it.
    dbus_message_set_auto_start(call, FALSE);
    bloodcast_ask(bus, call, 5000, status_came, NULL);
}
