// Handing files to apps from Flathub, which can't open a path that is not theirs: the desktop's portal gives them a way in.
#include "clipboard.h"
#include <fcntl.h>
#include <unistd.h>

#define PORTAL "org.freedesktop.portal.Documents"
#define MOST 16 // files that the bus takes at once

bool bloodcast_can_transfer(void) {
    DBusConnection *bus = bloodcast_bus();
    return bus && dbus_connection_can_send_type(bus, DBUS_TYPE_UNIX_FD) && dbus_bus_name_has_owner(bus, PORTAL, NULL);
}

static DBusMessage *ask(DBusMessage *call) {
    DBusMessage *answer = dbus_connection_send_with_reply_and_block(bloodcast_bus(), call, 700, NULL);
    dbus_message_unref(call);
    return answer;
}

static DBusMessage *call_of(const char *method) { return dbus_message_new_method_call(PORTAL, "/org/freedesktop/portal/documents", "org.freedesktop.portal.FileTransfer", method); }

static void add_options(DBusMessageIter *call) {
    DBusMessageIter options;
    dbus_message_iter_open_container(call, DBUS_TYPE_ARRAY, "{sv}", &options);
    dbus_message_iter_close_container(call, &options);
}

// The paths from `*at` on, as many as fit into one message.
static bool add_files(const char *key, const char **at) {
    DBusMessage *call = call_of("AddFiles");
    DBusMessageIter all, files;
    bool there = true;
    dbus_message_iter_init_append(call, &all);
    dbus_message_iter_append_basic(&all, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&all, DBUS_TYPE_ARRAY, "h", &files);
    for (int i = 0; i < MOST && **at; i++) {
        size_t len = strcspn(*at, "\n");
        char *path = strndup(*at, len);
        int fd = open(path, O_PATH | O_CLOEXEC);
        there = there && fd >= 0 && dbus_message_iter_append_basic(&files, DBUS_TYPE_UNIX_FD, &fd);
        if (fd >= 0) close(fd);
        free(path);
        *at += len + ((*at)[len] == '\n');
    }
    dbus_message_iter_close_container(&all, &files);
    add_options(&all);
    if (!there) return dbus_message_unref(call), false;
    DBusMessage *answer = ask(call);
    there = answer && dbus_message_get_type(answer) == DBUS_MESSAGE_TYPE_METHOD_RETURN;
    if (answer) dbus_message_unref(answer);
    return there;
}

char *bloodcast_transfer(const char *paths) {
    if (!bloodcast_can_transfer()) return NULL;
    DBusMessage *call = call_of("StartTransfer");
    DBusMessageIter all;
    dbus_message_iter_init_append(call, &all);
    add_options(&all);
    DBusMessage *answer = ask(call);
    const char *said;
    char *key = answer && dbus_message_get_args(answer, NULL, DBUS_TYPE_STRING, &said, DBUS_TYPE_INVALID) ? strdup(said) : NULL;
    if (answer) dbus_message_unref(answer);
    while (key && *paths) if (!add_files(key, &paths)) free(key), key = NULL;
    return key;
}
