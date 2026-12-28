// Keeping the computer awake, and its display on.
#include "host.h"
#include <unistd.h>

static uint32_t cookie;
static int lock = -1;

static DBusMessage *ask(DBusConnection *bus, DBusMessage *call) {
    DBusMessage *answer = bus && call ? dbus_connection_send_with_reply_and_block(bus, call, 1500, NULL) : NULL;
    if (call) dbus_message_unref(call);
    return answer;
}

// The desktop's own way, which keeps the display on too. It forgets us when we leave the bus.
static bool hold_display(void) {
    static const char *const paths[] = { "/org/freedesktop/ScreenSaver", "/ScreenSaver" };
    const char *who = "Bloodcast", *why = "Keep Awake";
    for (int i = 0; i < 2 && !cookie; i++) {
        DBusMessage *call = dbus_message_new_method_call("org.freedesktop.ScreenSaver", paths[i], "org.freedesktop.ScreenSaver", "Inhibit");
        dbus_message_append_args(call, DBUS_TYPE_STRING, &who, DBUS_TYPE_STRING, &why, DBUS_TYPE_INVALID);
        DBusMessage *answer = ask(bloodcast_bus(), call);
        if (answer) dbus_message_get_args(answer, NULL, DBUS_TYPE_UINT32, &cookie, DBUS_TYPE_INVALID), dbus_message_unref(answer);
    }
    return cookie;
}

// systemd's, or elogind's, for desktops that have nothing of their own. It holds as long as the file is open.
static bool hold_system(void) {
    const char *what = "idle", *who = "Bloodcast", *why = "Keep Awake", *how = "block";
    DBusConnection *bus = dbus_bus_get_private(DBUS_BUS_SYSTEM, NULL);
    if (!bus) return false;
    dbus_connection_set_exit_on_disconnect(bus, FALSE);
    DBusMessage *call = dbus_message_new_method_call("org.freedesktop.login1", "/org/freedesktop/login1", "org.freedesktop.login1.Manager", "Inhibit");
    dbus_message_append_args(call, DBUS_TYPE_STRING, &what, DBUS_TYPE_STRING, &who, DBUS_TYPE_STRING, &why, DBUS_TYPE_STRING, &how, DBUS_TYPE_INVALID);
    DBusMessage *answer = ask(bus, call);
    if (answer) dbus_message_get_args(answer, NULL, DBUS_TYPE_UNIX_FD, &lock, DBUS_TYPE_INVALID), dbus_message_unref(answer);
    dbus_connection_close(bus);
    dbus_connection_unref(bus);
    return lock >= 0;
}

uint64_t bloodcast_stay_awake(uint64_t on) {
    if (cookie) {
        DBusMessage *call = dbus_message_new_method_call("org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver", "org.freedesktop.ScreenSaver", "UnInhibit");
        dbus_message_append_args(call, DBUS_TYPE_UINT32, &cookie, DBUS_TYPE_INVALID);
        bloodcast_ask(bloodcast_bus(), call, 5000, NULL, NULL);
        cookie = 0;
    }
    if (lock >= 0) close(lock), lock = -1;
    if (!on) return 1;
    bool display = hold_display(), system = hold_system();
    return display || system;
}
