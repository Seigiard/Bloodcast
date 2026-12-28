// What the user has set in their desktop: less motion, more contrast, the icon theme.
#include "settings.h"
#include "icons.h"
#include <strings.h>

#define PORTAL "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.portal.Settings"

static struct { const char *group, *key; char *value; } settings[] = {
    { "org.freedesktop.appearance", "contrast", NULL }, { "org.freedesktop.appearance", "reduced-motion", NULL }, { "org.gnome.desktop.interface", "enable-animations", NULL },
    { "org.gnome.desktop.interface", "icon-theme", NULL }, { "org.gnome.desktop.a11y.interface", "high-contrast", NULL }, { "org.kde.kdeglobals.KDE", "AnimationDurationFactor", NULL },
    { "org.kde.kdeglobals.Icons", "Theme", NULL }, { "org.freedesktop.appearance", "color-scheme", NULL }, { "org.freedesktop.appearance", "accent-color", NULL }, { "org.gnome.desktop.interface", "gtk-theme", NULL },
    { "org.gnome.desktop.interface", "cursor-theme", NULL }, { "org.gnome.desktop.interface", "cursor-size", NULL },
    { "org.gnome.desktop.input-sources", "sources", NULL },
};
#define COUNT (sizeof settings / sizeof *settings)

static bool known;
bool bloodcast_settings_known(void) { return known; }

const char *bloodcast_setting(const char *key) {
    for (size_t i = 0; i < COUNT; i++) if (!strcmp(settings[i].key, key)) return settings[i].value;
    return NULL;
}

static void take_value(const char *group, const char *key, DBusMessageIter *value) {
    while (dbus_message_iter_get_arg_type(value) == DBUS_TYPE_VARIANT) {
        DBusMessageIter inside;
        dbus_message_iter_recurse(value, &inside);
        *value = inside;
    }
    char *text = NULL;
    DBusBasicValue v;
    switch (dbus_message_iter_get_arg_type(value)) {
        case DBUS_TYPE_STRING: dbus_message_iter_get_basic(value, &v), text = strdup(v.str); break;
        case DBUS_TYPE_UINT32: dbus_message_iter_get_basic(value, &v), text = bloodcast_format("%u", v.u32); break;
        case DBUS_TYPE_INT32: dbus_message_iter_get_basic(value, &v), text = bloodcast_format("%d", v.i32); break;
        case DBUS_TYPE_BOOLEAN: dbus_message_iter_get_basic(value, &v), text = strdup(v.bool_val ? "true" : "false"); break;
        case DBUS_TYPE_DOUBLE: dbus_message_iter_get_basic(value, &v), text = bloodcast_format("%g", v.dbl); break;
        case DBUS_TYPE_STRUCT: {
            // A color: three parts, or numbers out of range for none.
            DBusMessageIter part;
            uint32_t rgb = 0;
            bool ok = true;
            dbus_message_iter_recurse(value, &part);
            for (int i = 0; i < 3 && ok; i++, dbus_message_iter_next(&part)) {
                ok = dbus_message_iter_get_arg_type(&part) == DBUS_TYPE_DOUBLE;
                if (ok) dbus_message_iter_get_basic(&part, &v);
                ok = ok && v.dbl >= 0 && v.dbl <= 1;
                if (ok) rgb = rgb << 8 | (uint32_t)(v.dbl * 255 + 0.5);
            }
            if (ok) text = bloodcast_format("%06x", rgb);
            break;
        }
        case DBUS_TYPE_ARRAY: {
            // What the user writes with, each a kind and a name. "ibus" when an input method is among them.
            DBusMessageIter each, part;
            for (dbus_message_iter_recurse(value, &each); dbus_message_iter_get_arg_type(&each) == DBUS_TYPE_STRUCT; dbus_message_iter_next(&each)) {
                dbus_message_iter_recurse(&each, &part);
                if (dbus_message_iter_get_arg_type(&part) != DBUS_TYPE_STRING) break;
                dbus_message_iter_get_basic(&part, &v);
                if (!text || !strcmp(v.str, "ibus")) free(text), text = strdup(v.str);
            }
            break;
        }
        default: return;
    }
    for (size_t i = 0; i < COUNT; i++) {
        if (strcmp(settings[i].group, group) || strcmp(settings[i].key, key)) continue;
        free(settings[i].value);
        settings[i].value = text;
        return;
    }
    free(text);
}

static void all_came(DBusMessage *answer, void *unused) {
    (void)unused;
    DBusMessageIter all, groups;
    known = true;
    bloodcast_check_icons();
    if (!answer || !dbus_message_iter_init(answer, &all) || dbus_message_iter_get_arg_type(&all) != DBUS_TYPE_ARRAY) return bloodcast_tray_colors();
    for (dbus_message_iter_recurse(&all, &groups); dbus_message_iter_get_arg_type(&groups) == DBUS_TYPE_DICT_ENTRY; dbus_message_iter_next(&groups)) {
        DBusMessageIter group, pairs;
        const char *name;
        dbus_message_iter_recurse(&groups, &group);
        dbus_message_iter_get_basic(&group, &name);
        dbus_message_iter_next(&group);
        for (dbus_message_iter_recurse(&group, &pairs); dbus_message_iter_get_arg_type(&pairs) == DBUS_TYPE_DICT_ENTRY; dbus_message_iter_next(&pairs)) {
            DBusMessageIter pair;
            const char *key;
            dbus_message_iter_recurse(&pairs, &pair);
            dbus_message_iter_get_basic(&pair, &key);
            dbus_message_iter_next(&pair);
            take_value(name, key, &pair);
        }
    }
    bloodcast_tray_colors();
}

static DBusHandlerResult heard(DBusConnection *bus, DBusMessage *m, void *unused) {
    (void)bus, (void)unused;
    DBusMessageIter all;
    if (!dbus_message_is_signal(m, "org.freedesktop.portal.Settings", "SettingChanged") || !dbus_message_iter_init(m, &all)) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    const char *group, *key;
    dbus_message_iter_get_basic(&all, &group);
    dbus_message_iter_next(&all);
    dbus_message_iter_get_basic(&all, &key);
    dbus_message_iter_next(&all);
    take_value(group, key, &all);
    bloodcast_tray_colors();
    bloodcast_check_icons();
    return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
}

void bloodcast_settings_read(void) {
    DBusConnection *bus = bloodcast_bus();
    if (!bus) return;
    dbus_bus_add_match(bus, "type='signal',interface='org.freedesktop.portal.Settings',member='SettingChanged'", NULL);
    dbus_connection_add_filter(bus, heard, NULL, NULL);
    DBusMessage *call = dbus_message_new_method_call(PORTAL, "ReadAll");
    static const char *const groups[] = { "org.freedesktop.appearance", "org.gnome.desktop.interface", "org.gnome.desktop.a11y.interface", "org.kde.kdeglobals.KDE", "org.kde.kdeglobals.Icons", "org.gnome.desktop.input-sources" };
    const char *const *list = groups;
    dbus_message_append_args(call, DBUS_TYPE_ARRAY, DBUS_TYPE_STRING, &list, (int)(sizeof groups / sizeof *groups), DBUS_TYPE_INVALID);
    bloodcast_ask(bus, call, 10000, all_came, NULL);
}

static bool is(const char *key, const char *value) {
    const char *now = bloodcast_setting(key);
    return now && !strcasecmp(now, value);
}

uint64_t bloodcast_less_motion(void) { return is("enable-animations", "false") || is("reduced-motion", "1") || is("AnimationDurationFactor", "0"); }
uint64_t bloodcast_more_contrast(void) { return is("contrast", "1") || is("high-contrast", "true"); }
