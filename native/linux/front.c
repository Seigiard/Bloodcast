// The app in front on GNOME, which tells nobody. Its apps say of their windows which one is in use, to whatever helps
// the user to read them. That is all we ask for. Apps made with other toolkits only do so when such help is turned on.
// And its overview, and how it has apps quit.
#include "desktop.h"
#include "window.h"
#include <unistd.h>

#define READABLE "org.a11y.atspi.Accessible"
// The number of the bit "active" in a window's state.
#define ACTIVE 1

static unsigned left;
static char *front; // whose window is the active one, as the bus knows it

static void send_to(DBusConnection *bus, const char *who, const char *path, const char *what, DBusPendingCallNotifyFunction done) {
    DBusMessage *call = dbus_message_new_method_call(who, path, READABLE, what);
    DBusPendingCall *pending = NULL;
    if (call && dbus_connection_send_with_reply(bus, call, &pending, 1000) && pending) {
        left++;
        dbus_pending_call_set_notify(pending, done, bus, NULL);
        dbus_pending_call_unref(pending);
    }
    if (call) dbus_message_unref(call);
}

static void state_came(DBusPendingCall *pending, void *bus) {
    (void)bus;
    DBusMessage *answer = dbus_pending_call_steal_reply(pending);
    const dbus_uint32_t *bits = NULL;
    int count = 0;
    left--;
    if (!front && dbus_message_get_args(answer, NULL, DBUS_TYPE_ARRAY, DBUS_TYPE_UINT32, &bits, &count, DBUS_TYPE_INVALID) && count && bits[0] >> ACTIVE & 1) front = strdup(dbus_message_get_sender(answer));
    dbus_message_unref(answer);
}

// Asks each of the things in `answer`, a list of names on the bus and paths.
static void ask_each(DBusConnection *bus, DBusMessage *answer, const char *what, DBusPendingCallNotifyFunction done) {
    DBusMessageIter all, list;
    if (!dbus_message_has_signature(answer, "a(so)")) return;
    // We are in no state to answer meanwhile.
    const char *us = bloodcast_reader_name();
    dbus_message_iter_init(answer, &all);
    dbus_message_iter_recurse(&all, &list);
    for (int i = 0; i < 100 && dbus_message_iter_get_arg_type(&list) == DBUS_TYPE_STRUCT; i++, dbus_message_iter_next(&list)) {
        DBusMessageIter one;
        const char *who, *path;
        dbus_message_iter_recurse(&list, &one);
        dbus_message_iter_get_basic(&one, &who);
        dbus_message_iter_next(&one);
        dbus_message_iter_get_basic(&one, &path);
        if (*who && (!us || strcmp(who, us))) send_to(bus, who, path, what, done);
    }
}

static void windows_came(DBusPendingCall *pending, void *bus) {
    DBusMessage *answer = dbus_pending_call_steal_reply(pending);
    left--;
    ask_each(bus, answer, "GetState", state_came);
    dbus_message_unref(answer);
}

static DBusMessage *answer_to(DBusConnection *bus, DBusMessage *call, int ms) {
    dbus_message_set_auto_start(call, FALSE);
    DBusMessage *answer = dbus_connection_send_with_reply_and_block(bus, call, ms, NULL);
    dbus_message_unref(call);
    return answer;
}

// The name an app has for itself, which most often is that of its program or desktop file, to free.
static char *own_name(DBusConnection *bus, const char *who) {
    const char *of = READABLE, *key = "Name", *name;
    DBusMessage *call = dbus_message_new_method_call(who, "/org/a11y/atspi/accessible/root", DBUS_INTERFACE_PROPERTIES, "Get");
    dbus_message_append_args(call, DBUS_TYPE_STRING, &of, DBUS_TYPE_STRING, &key, DBUS_TYPE_INVALID);
    DBusMessage *answer = answer_to(bus, call, 100);
    char *found = NULL;
    if (answer && dbus_message_has_signature(answer, "v")) {
        DBusMessageIter all, value;
        dbus_message_iter_init(answer, &all);
        dbus_message_iter_recurse(&all, &value);
        if (dbus_message_iter_get_arg_type(&value) == DBUS_TYPE_STRING) dbus_message_iter_get_basic(&value, &name), found = strdup(name);
    }
    if (answer) dbus_message_unref(answer);
    return found;
}

// The process of `who` on the bus, or 0.
static int process_of(DBusConnection *bus, const char *who) {
    DBusMessage *call = dbus_message_new_method_call(DBUS_SERVICE_DBUS, DBUS_PATH_DBUS, DBUS_INTERFACE_DBUS, "GetConnectionUnixProcessID");
    dbus_message_append_args(call, DBUS_TYPE_STRING, &who, DBUS_TYPE_INVALID);
    DBusMessage *answer = answer_to(bus, call, 100);
    dbus_uint32_t pid = 0;
    if (answer) dbus_message_get_args(answer, NULL, DBUS_TYPE_UINT32, &pid, DBUS_TYPE_INVALID), dbus_message_unref(answer);
    return (int)pid;
}

static char *program_of(DBusConnection *bus, const char *who) {
    char at[64], program[4096];
    int pid = process_of(bus, who);
    snprintf(at, sizeof at, "/proc/%d/exe", pid);
    ssize_t n = pid ? readlink(at, program, sizeof program - 1) : -1;
    if (n <= 0) return NULL;
    program[n] = 0;
    return strdup(strrchr(program, '/') + 1);
}

static char *ask(void) {
    if (!bloodcast_bus()) return NULL;
    const char *address = NULL;
    DBusMessage *where = answer_to(bloodcast_bus(), dbus_message_new_method_call("org.a11y.Bus", "/org/a11y/bus", "org.a11y.Bus", "GetAddress"), 100);
    DBusConnection *bus = where && dbus_message_get_args(where, NULL, DBUS_TYPE_STRING, &address, DBUS_TYPE_INVALID) ? dbus_connection_open_private(address, NULL) : NULL;
    if (where) dbus_message_unref(where);
    if (!bus) return NULL;
    dbus_connection_set_exit_on_disconnect(bus, FALSE);
    char *name = NULL;
    DBusMessage *apps = dbus_bus_register(bus, NULL) ? answer_to(bus, dbus_message_new_method_call("org.a11y.atspi.Registry", "/org/a11y/atspi/accessible/root", READABLE, "GetChildren"), 100) : NULL;
    if (apps) {
        left = 0;
        ask_each(bus, apps, "GetChildren", windows_came);
        dbus_message_unref(apps);
        // One that hangs is not waited for.
        uint64_t end = bloodcast_now_ns() + 60000000u;
        for (uint64_t now; left && !front && (now = bloodcast_now_ns()) < end;) if (!dbus_connection_read_write_dispatch(bus, (int)((end - now) / 1000000u) + 1)) break;
    }
    if (front) {
        name = own_name(bus, front);
        if (!bloodcast_app_of(name)) {
            char *program = program_of(bus, front);
            if (!name || bloodcast_app_of(program)) free(name), name = program;
            else free(program);
        }
    }
    free(front);
    front = NULL;
    dbus_connection_close(bus);
    dbus_connection_unref(bus);
    return name;
}

// What the app in front is called, as `bloodcast_app_of` takes it, to free, or NULL when no app says that it is.
char *bloodcast_gnome_front(void) {
    static char *last;
    static uint64_t asked_at;
    // The palette asks twice when it opens.
    if (!asked_at || bloodcast_now_ns() - asked_at > 100000000u) free(last), last = ask();
    asked_at = bloodcast_now_ns();
    return last ? strdup(last) : NULL;
}

// --- GNOME's apps on the bus. GNOME starts many of its own through it, and then no scope of theirs tells that they run.

static DBusMessage *names_call(void) { return dbus_message_new_method_call(DBUS_SERVICE_DBUS, DBUS_PATH_DBUS, DBUS_INTERFACE_DBUS, "ListNames"); }

// The id of a desktop file, which is the app's name on the bus, to free, or NULL when it can't be one.
static char *id_of(const char *desktop_file) {
    const char *name = strrchr(desktop_file, '/');
    char *id = strdup(name ? name + 1 : desktop_file), *end = strstr(id, ".desktop");
    if (end) *end = 0;
    if (dbus_validate_bus_name(id, NULL)) return id;
    free(id);
    return NULL;
}

// Where an app with this id has its things on the bus, to free.
static char *place_of(const char *id, const char *below) {
    char *path = bloodcast_format("/%s%s", id, below);
    for (char *c = path; *c; c++) *c = *c == '.' ? '/' : *c == '-' ? '_' : *c;
    return path;
}

// A question to all of them.
typedef struct { Text open; size_t left; void (*done)(char *paths); } Round;
typedef struct { Round *round; char *path; } Asked;

static void one_less(Round *r) {
    if (--r->left) return;
    r->done(r->open.data);
    free(r);
}

// Asks an app for its windows, which are what is below that place.
static DBusMessage *windows_call(const char *id) {
    char *place = place_of(id, "/window");
    DBusMessage *call = dbus_message_new_method_call(id, place, DBUS_INTERFACE_INTROSPECTABLE, "Introspect");
    free(place);
    if (call) dbus_message_set_auto_start(call, FALSE);
    return call;
}

static bool has_windows(DBusMessage *answer) {
    const char *below;
    return answer && dbus_message_get_args(answer, NULL, DBUS_TYPE_STRING, &below, DBUS_TYPE_INVALID) && strstr(below, "<node name");
}

static void app_told(DBusMessage *answer, void *data) {
    Asked *a = data;
    if (has_windows(answer)) bloodcast_add(&a->round->open, a->path), bloodcast_add(&a->round->open, "\n");
    one_less(a->round);
    free(a->path);
    free(a);
}

static void names_told(DBusMessage *answer, void *data) {
    Round *r = data;
    char **all = NULL;
    int count = 0;
    if (answer && dbus_message_get_args(answer, NULL, DBUS_TYPE_ARRAY, DBUS_TYPE_STRING, &all, &count, DBUS_TYPE_INVALID)) {
        for (int i = 0; i < count; i++) {
            const char *path = all[i][0] == ':' ? NULL : bloodcast_app_with_id(all[i]);
            if (!path) continue;
            Asked *a = malloc(sizeof *a);
            *a = (Asked){ r, strdup(path) };
            r->left++;
            bloodcast_ask(bloodcast_bus(), windows_call(all[i]), 200, app_told, a);
        }
        dbus_free_string_array(all);
    }
    one_less(r);
}

// Finds out which apps have a window, for `done`: their desktop files, one in each line, to free, or NULL.
void bloodcast_gnome_apps(void (*done)(char *paths)) {
    Round *r = calloc(1, sizeof *r);
    r->left = 1;
    r->done = done;
    bloodcast_ask(bloodcast_bus(), names_call(), 200, names_told, r);
}

// The process of the app of a desktop file, or 0 when it is not on the bus.
int bloodcast_bus_process(const char *desktop_file) {
    char *id = bloodcast_bus() ? id_of(desktop_file) : NULL;
    int pid = id ? process_of(bloodcast_bus(), id) : 0;
    free(id);
    return pid;
}

// Asks the app that is `who` on the bus to quit, as GNOME's own dock does: many an app has that among what it tells the
// bus it can do. `path` is where its id puts it. Returns whether this one has.
static bool asked_to_quit(const char *who, const char *path) {
    static const char actions[] = "org.gtk.Actions";
    const char *quit = "quit";
    char **all = NULL;
    int count = 0;
    bool has = false;
    DBusMessage *answer = answer_to(bloodcast_bus(), dbus_message_new_method_call(who, path, actions, "List"), 500);
    if (answer && dbus_message_get_args(answer, NULL, DBUS_TYPE_ARRAY, DBUS_TYPE_STRING, &all, &count, DBUS_TYPE_INVALID)) {
        for (int i = 0; i < count; i++) has |= !strcmp(all[i], quit);
        dbus_free_string_array(all);
    }
    if (answer) dbus_message_unref(answer);
    if (!has) return false;
    DBusMessage *call = dbus_message_new_method_call(who, path, actions, "Activate");
    DBusMessageIter args, none;
    dbus_message_iter_init_append(call, &args);
    dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &quit);
    dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "v", &none);
    dbus_message_iter_close_container(&args, &none);
    // With leave to come to the front, for what it may ask about unsaved work.
    char *token = bloodcast_front_token_for(who, 1500);
    bloodcast_add_token(&args, token);
    free(token);
    dbus_message_set_no_reply(call, TRUE);
    dbus_connection_send(bloodcast_bus(), call, NULL);
    dbus_connection_flush(bloodcast_bus());
    dbus_message_unref(call);
    return true;
}

static void still_there(DBusMessage *answer, void *id) {
    if (has_windows(answer)) {
        char *place = place_of(id, ""), *token = bloodcast_front_token(id);
        DBusMessage *call = dbus_message_new_method_call(id, place, "org.freedesktop.Application", "Activate");
        DBusMessageIter args;
        dbus_message_iter_init_append(call, &args);
        bloodcast_add_token(&args, token);
        dbus_message_set_auto_start(call, FALSE);
        bloodcast_ask(bloodcast_bus(), call, 1000, NULL, NULL);
        free(token);
        free(place);
    }
    free(id);
}

static void look_again(void *id) { bloodcast_ask(bloodcast_bus(), windows_call(id), 300, still_there, id); }

// An app that is still there after a moment asks about unsaved work, and the newest ones do so without coming to the
// front. Those that the bus may start show their windows when it asks them to; others could open another one.
static void bring_question(const char *desktop_file, const char *id) {
    char *text = bloodcast_read_file(desktop_file, NULL), *on_bus = text ? bloodcast_entry(text, "Desktop Entry", "DBusActivatable", false) : NULL;
    if (on_bus && !strcmp(on_bus, "true")) bloodcast_after(500, look_again, strdup(id));
    free(on_bus);
    free(text);
}

// Asks the app of a desktop file, which runs as these processes, to quit. Returns whether it can be asked.
bool bloodcast_gnome_quit(const char *desktop_file, const int *ids, size_t count) {
    char *id = bloodcast_bus() ? id_of(desktop_file) : NULL;
    if (!id) return false;
    char *place = place_of(id, ""), **all = NULL;
    bool asked = asked_to_quit(id, place);
    if (asked) bring_question(desktop_file, id);
    // One that may run several times, as the calculator does, goes without a name.
    int names = 0;
    DBusMessage *answer = asked ? NULL : answer_to(bloodcast_bus(), names_call(), 500);
    if (answer && dbus_message_get_args(answer, NULL, DBUS_TYPE_ARRAY, DBUS_TYPE_STRING, &all, &names, DBUS_TYPE_INVALID)) {
        for (int i = 0; i < names; i++) {
            int pid = all[i][0] == ':' ? process_of(bloodcast_bus(), all[i]) : 0;
            for (size_t k = 0; pid && k < count; k++) if (ids[k] == pid) {
                asked |= asked_to_quit(all[i], place);
                break;
            }
        }
        dbus_free_string_array(all);
    }
    if (answer) dbus_message_unref(answer);
    free(place);
    free(id);
    return asked;
}

// GNOME's overview covers our windows and takes the keys, but tells no window that it lost the keyboard.
static DBusHandlerResult overview_came(DBusConnection *bus, DBusMessage *m, void *unused) {
    (void)bus, (void)unused;
    DBusMessageIter all, pairs;
    if (!dbus_message_is_signal(m, "org.freedesktop.DBus.Properties", "PropertiesChanged") || !dbus_message_has_path(m, "/org/gnome/Shell") || !dbus_message_has_signature(m, "sa{sv}as")) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    dbus_message_iter_init(m, &all);
    dbus_message_iter_next(&all);
    for (dbus_message_iter_recurse(&all, &pairs); dbus_message_iter_get_arg_type(&pairs) == DBUS_TYPE_DICT_ENTRY; dbus_message_iter_next(&pairs)) {
        DBusMessageIter pair, value;
        const char *name;
        dbus_bool_t open = FALSE;
        dbus_message_iter_recurse(&pairs, &pair);
        dbus_message_iter_get_basic(&pair, &name);
        dbus_message_iter_next(&pair);
        dbus_message_iter_recurse(&pair, &value);
        if (strcmp(name, "OverviewActive") || dbus_message_iter_get_arg_type(&value) != DBUS_TYPE_BOOLEAN) continue;
        dbus_message_iter_get_basic(&value, &open);
        for (Window **w = bloodcast_windows(); open && *w; w++) if (((*w)->kind & WINDOW_KIND_MASK) == WINDOW_PANEL) bloodcast_dismiss(*w);
    }
    return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
}

// Closes the overview, which is open after logging in, so that a window of ours can be seen.
void bloodcast_gnome_make_way(void) {
    DBusConnection *bus = bloodcast_bus();
    if (!bus) return;
    static bool listens;
    if (!listens) {
        dbus_bus_add_match(bus, "type='signal',path='/org/gnome/Shell',interface='org.freedesktop.DBus.Properties',member='PropertiesChanged'", NULL);
        dbus_connection_add_filter(bus, overview_came, NULL, NULL);
        listens = true;
    }
    DBusMessage *call = dbus_message_new_method_call("org.gnome.Shell", "/org/gnome/Shell", "org.freedesktop.DBus.Properties", "Set");
    const char *of = "org.gnome.Shell", *name = "OverviewActive";
    dbus_bool_t open = FALSE;
    DBusMessageIter all, value;
    dbus_message_iter_init_append(call, &all);
    dbus_message_iter_append_basic(&all, DBUS_TYPE_STRING, &of);
    dbus_message_iter_append_basic(&all, DBUS_TYPE_STRING, &name);
    dbus_message_iter_open_container(&all, DBUS_TYPE_VARIANT, "b", &value);
    dbus_message_iter_append_basic(&value, DBUS_TYPE_BOOLEAN, &open);
    dbus_message_iter_close_container(&all, &value);
    dbus_message_set_no_reply(call, TRUE);
    dbus_message_set_auto_start(call, FALSE);
    dbus_connection_send(bus, call, NULL);
    dbus_connection_flush(bus);
    dbus_message_unref(call);
}
