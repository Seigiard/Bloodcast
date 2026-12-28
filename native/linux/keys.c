// What the keys mean, the same for X11 and Wayland.
#include "window.h"
#include <xkbcommon/xkbcommon-compose.h>
#include <xkbcommon/xkbcommon.h>

static int32_t named_key(xkb_keysym_t sym) {
    if (sym >= XKB_KEY_F1 && sym <= XKB_KEY_F12) return KEY_F1 + (int32_t)(sym - XKB_KEY_F1);
    switch (sym) {
        case XKB_KEY_Tab: case XKB_KEY_ISO_Left_Tab: case XKB_KEY_KP_Tab: return KEY_TAB;
        case XKB_KEY_Return: case XKB_KEY_KP_Enter: return KEY_ENTER;
        case XKB_KEY_Escape: return KEY_ESCAPE;
        case XKB_KEY_BackSpace: return KEY_BACKSPACE;
        case XKB_KEY_space: case XKB_KEY_KP_Space: return KEY_SPACE;
        case XKB_KEY_Up: case XKB_KEY_KP_Up: return KEY_UP;
        case XKB_KEY_Down: case XKB_KEY_KP_Down: return KEY_DOWN;
        case XKB_KEY_Left: case XKB_KEY_KP_Left: return KEY_LEFT;
        case XKB_KEY_Right: case XKB_KEY_KP_Right: return KEY_RIGHT;
        case XKB_KEY_Insert: case XKB_KEY_KP_Insert: return KEY_INSERT;
        case XKB_KEY_Delete: case XKB_KEY_KP_Delete: return KEY_DELETE;
        case XKB_KEY_Home: case XKB_KEY_KP_Home: return KEY_HOME;
        case XKB_KEY_End: case XKB_KEY_KP_End: return KEY_END;
        case XKB_KEY_Page_Up: case XKB_KEY_KP_Page_Up: return KEY_PAGE_UP;
        case XKB_KEY_Page_Down: case XKB_KEY_KP_Page_Down: return KEY_PAGE_DOWN;
        default: return 0;
    }
}

static struct xkb_compose_state *compose_of(struct xkb_context *context) {
    const char *locale = getenv("LC_ALL");
    if (!locale || !*locale) locale = getenv("LC_CTYPE");
    if (!locale || !*locale) locale = getenv("LANG");
    struct xkb_compose_table *table = NULL;
    if (locale && *locale && strcmp(locale, "C") && strcmp(locale, "POSIX")) table = xkb_compose_table_new_from_locale(context, locale, XKB_COMPOSE_COMPILE_NO_FLAGS);
    if (!table) table = xkb_compose_table_new_from_locale(context, "en_US.UTF-8", XKB_COMPOSE_COMPILE_NO_FLAGS);
    if (!table) return NULL;
    struct xkb_compose_state *state = xkb_compose_state_new(table, XKB_COMPOSE_STATE_NO_FLAGS);
    xkb_compose_table_unref(table);
    return state;
}

void bloodcast_keyboard_set(Keyboard *k, struct xkb_keymap *map, struct xkb_state *state) {
    xkb_state_unref(k->state);
    xkb_keymap_unref(k->map);
    k->map = map;
    k->state = state;
}

uint32_t bloodcast_keyboard_mods(const Keyboard *k) {
    if (!k->state) return 0;
    static const struct { const char *name; uint32_t is; } known[] = {
        { XKB_MOD_NAME_CTRL, MOD_CTRL }, { XKB_MOD_NAME_SHIFT, MOD_SHIFT }, { XKB_MOD_NAME_ALT, MOD_ALT }, { XKB_MOD_NAME_LOGO, MOD_SUPER },
    };
    uint32_t mods = 0;
    for (int i = 0; i < 4; i++) if (xkb_state_mod_name_is_active(k->state, known[i].name, XKB_STATE_MODS_EFFECTIVE) > 0) mods |= known[i].is;
    return mods;
}

bool bloodcast_key_repeats(const Keyboard *k, uint32_t code) { return k->map && xkb_keymap_key_repeats(k->map, code); }

static void type(Window *w, uint32_t ch, uint32_t mods) {
    bool text = ch >= 32 && ch != 127 && !(ch >= 0xD800 && ch <= 0xDFFF) && !(ch >= 0xF700 && ch <= 0xF8FF) && ch <= 0x10FFFF;
    if (text) bloodcast_push(w, (HostEvent){ .kind = EV_TEXT, .mods = mods, .b = (int32_t)ch });
}

// Dead keys and the Compose key. True when a sequence took the key.
static bool compose(Window *w, Keyboard *k, xkb_keysym_t sym, uint32_t mods, bool repeat) {
    if (repeat) return k->composing;
    if (!k->compose && k->context) k->compose = compose_of(k->context);
    struct xkb_compose_state *state = k->compose;
    if (!state || xkb_compose_state_feed(state, sym) == XKB_COMPOSE_FEED_IGNORED) return false;
    if (mods & (MOD_CTRL | MOD_ALT | MOD_SUPER)) {
        xkb_compose_state_reset(state);
        return k->composing = false;
    }
    enum xkb_compose_status now = xkb_compose_state_get_status(state);
    if (now == XKB_COMPOSE_COMPOSED) {
        char text[128];
        xkb_compose_state_get_utf8(state, text, sizeof text);
        for (const unsigned char *at = (const unsigned char *)text; *at;) {
            uint32_t ch = *at < 0x80 ? *at : *at < 0xE0 ? *at & 31u : *at < 0xF0 ? *at & 15u : *at & 7u;
            for (at++; (*at & 0xC0) == 0x80; at++) ch = ch << 6 | (*at & 63u);
            type(w, ch, mods);
        }
    }
    if (now == XKB_COMPOSE_COMPOSED || now == XKB_COMPOSE_CANCELLED) xkb_compose_state_reset(state);
    return k->composing = now != XKB_COMPOSE_NOTHING;
}

// The letter a shortcut is written with. On a layout without Latin letters the one that the first layout
// with them has on that key counts, as in every other app.
static uint32_t chord_letter(const Keyboard *k, uint32_t code, xkb_keysym_t sym) {
    uint32_t ch = xkb_keysym_to_utf32(xkb_keysym_to_lower(sym));
    if (ch < 128) return ch;
    for (xkb_layout_index_t i = 0; i < xkb_keymap_num_layouts_for_key(k->map, code); i++) {
        const xkb_keysym_t *syms;
        if (xkb_keymap_key_get_syms_by_level(k->map, code, i, 0, &syms) == 1 && syms[0] >= XKB_KEY_space && syms[0] <= XKB_KEY_asciitilde) return syms[0];
    }
    // Only one layout is set up. Letters are where they are on an American keyboard then.
    static const char rows[] = "1234567890-=\b\tqwertyuiop[]\r\0asdfghjkl;'`\0\\zxcvbnm,./";
    return code >= 10 && code < 10 + sizeof rows - 1 && rows[code - 10] >= ' ' ? (uint32_t)rows[code - 10] : ch;
}

void bloodcast_key_down(Window *w, Keyboard *k, uint32_t code, bool repeat) {
    if (!k->state) return;
    xkb_keysym_t sym = xkb_state_key_get_one_sym(k->state, code);
    uint32_t mods = bloodcast_keyboard_mods(k);
    int32_t named = named_key(sym);
    uint32_t letter = named ? 0 : chord_letter(k, code, sym);
    if (bloodcast_recorded(mods, named ? named : letter >= 32 && letter < 0xF700 ? (int32_t)letter : 0)) return;
    if (compose(w, k, sym, mods, repeat)) return;
    uint32_t flags = mods | (repeat ? MOD_REPEAT : 0);
    if (named) {
        bloodcast_push(w, (HostEvent){ .kind = EV_KEY, .mods = flags, .a = named });
    } else if (mods & (MOD_CTRL | MOD_SUPER)) {
        if (letter >= 32 && letter < 0xF700) bloodcast_push(w, (HostEvent){ .kind = EV_KEY, .mods = flags, .a = (int32_t)letter });
    } else {
        // Where Alt types nothing else, Alt and a letter are a shortcut of the menu bar. There is none.
        type(w, xkb_state_key_get_utf32(k->state, code), flags & ~(uint32_t)MOD_ALT);
    }
}
