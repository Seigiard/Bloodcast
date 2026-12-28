// The pointers on X11, where every program brings the picture itself, from the desktop's theme.
#include "desktop.h"
#include "window.h"
#include <xcb/render.h>

static const struct { const char *names[3]; uint16_t in_font; } known[] = { [POINTER_TEXT] = { { "text", "xterm", "ibeam" }, 152 }, [POINTER_CROSS] = { { "crosshair", "cross", "tcross" }, 34 }, [POINTER_ARROW] = { { "default", "left_ptr", "arrow" }, 68 } };
#define COUNT (sizeof known / sizeof *known)

static xcb_cursor_t made[COUNT];

// The file of one in the theme `name` or one that it builds on, to free, or NULL.
static char *in_theme(const char *name, Pointer which, size_t *len, int deep) {
    char *own = bloodcast_format("%s/.icons", bloodcast_home()), *found = NULL, *more = NULL;
    const char *const *data = bloodcast_data_dirs();
    for (int i = -1; !found && (i < 0 || data[i]); i++) {
        char *in = i < 0 ? bloodcast_format("%s/%s", own, name) : bloodcast_format("%s/icons/%s", data[i], name);
        for (size_t k = 0; k < 3 && !found; k++) {
            char *path = bloodcast_format("%s/cursors/%s", in, known[which].names[k]);
            found = bloodcast_read_file(path, len);
            free(path);
        }
        if (!found && !more) {
            char *path = bloodcast_format("%s/index.theme", in), *about = bloodcast_read_file(path, NULL);
            more = about ? bloodcast_entry(about, "Icon Theme", "Inherits", false) : NULL;
            free(about);
            free(path);
        }
        free(in);
    }
    char *rest = more;
    for (char *next; !found && deep < 6 && (next = strsep(&rest, ",; "));) if (*next && !strchr(next, '/') && strcmp(next, name)) found = in_theme(next, which, len, deep + 1);
    free(more);
    free(own);
    return found;
}

static uint32_t number(const char *file, size_t len, size_t at) {
    uint32_t v = 0;
    if (at + 4 <= len) memcpy(&v, file + at, 4);
    return v;
}

static xcb_render_pictformat_t see_through(void) {
    xcb_render_query_pict_formats_reply_t *all = xcb_render_query_pict_formats_reply(bloodcast_x(), xcb_render_query_pict_formats(bloodcast_x()), NULL);
    xcb_render_pictformat_t found = 0;
    for (xcb_render_pictforminfo_iterator_t f = all ? xcb_render_query_pict_formats_formats_iterator(all) : (xcb_render_pictforminfo_iterator_t){}; f.rem && !found; xcb_render_pictforminfo_next(&f)) {
        if (f.data->type == XCB_RENDER_PICT_TYPE_DIRECT && f.data->depth == 32 && f.data->direct.alpha_mask == 255 && f.data->direct.alpha_shift == 24 && f.data->direct.red_shift == 16) found = f.data->id;
    }
    free(all);
    return found;
}

// A file has the same picture in several sizes. Its head and its list of what is in it are numbers of four bytes.
static xcb_cursor_t from_file(const char *file, size_t len, uint32_t size) {
    xcb_connection_t *x = bloodcast_x();
    size_t best = 0;
    uint32_t off = UINT32_MAX;
    if (len < 16 || memcmp(file, "Xcur", 4)) return 0;
    for (uint32_t i = 0; i < number(file, len, 12) && i < 256; i++) {
        size_t entry = number(file, len, 4) + (size_t)i * 12;
        uint32_t has = number(file, len, entry + 4), by = has > size ? has - size : size - has;
        if (number(file, len, entry) == 0xFFFD0002u && by < off) best = number(file, len, entry + 8), off = by;
    }
    uint32_t w = number(file, len, best + 16), h = number(file, len, best + 20);
    if (!best || !w || !h || w > 512 || h > 512 || best + 36 + (size_t)w * h * 4 > len) return 0;
    xcb_render_pictformat_t format = see_through();
    if (!format) return 0;
    xcb_pixmap_t pixels = xcb_generate_id(x);
    xcb_gcontext_t gc = xcb_generate_id(x);
    xcb_render_picture_t picture = xcb_generate_id(x);
    xcb_cursor_t cursor = xcb_generate_id(x);
    xcb_create_pixmap(x, 32, pixels, bloodcast_x_root(), (uint16_t)w, (uint16_t)h);
    xcb_create_gc(x, gc, pixels, 0, NULL);
    // Row by row, because a request can't be of any size.
    for (uint32_t row = 0; row < h; row++) xcb_put_image(x, XCB_IMAGE_FORMAT_Z_PIXMAP, pixels, gc, (uint16_t)w, 1, 0, (int16_t)row, 0, 32, w * 4, (const uint8_t *)file + best + 36 + (size_t)row * w * 4);
    xcb_render_create_picture(x, picture, pixels, format, 0, NULL);
    xcb_render_create_cursor(x, cursor, picture, (uint16_t)number(file, len, best + 24), (uint16_t)number(file, len, best + 28));
    xcb_render_free_picture(x, picture);
    xcb_free_gc(x, gc);
    xcb_free_pixmap(x, pixels);
    return cursor;
}

// Every X server has these, and after each its outline.
static xcb_cursor_t plain(Pointer which) {
    xcb_connection_t *x = bloodcast_x();
    xcb_font_t font = xcb_generate_id(x);
    xcb_cursor_t cursor = xcb_generate_id(x);
    xcb_open_font(x, font, 6, "cursor");
    xcb_create_glyph_cursor(x, cursor, font, font, known[which].in_font, known[which].in_font + 1, 0, 0, 0, 0xFFFF, 0xFFFF, 0xFFFF);
    xcb_close_font(x, font);
    return cursor;
}

xcb_cursor_t bloodcast_x_pointer(Pointer which) {
    if (made[which]) return made[which];
    const char *set = getenv("XCURSOR_THEME"), *asked = getenv("XCURSOR_SIZE");
    char *theme = set && *set ? strdup(set) : bloodcast_x_resource("Xcursor.theme"), *size = asked && *asked ? strdup(asked) : bloodcast_x_resource("Xcursor.size"), *dpi = bloodcast_x_resource("Xft.dpi");
    if (!theme) theme = bloodcast_x_setting("Gtk/CursorThemeName");
    uint32_t want = size ? (uint32_t)atoi(size) : 0;
    if (!want || want > 512) want = (uint32_t)((dpi ? atof(dpi) : 96) * 16 / 72);
    size_t len = 0;
    char *file = theme && *theme && !strchr(theme, '/') ? in_theme(theme, which, &len, 0) : NULL;
    if (!file) file = in_theme("default", which, &len, 0);
    made[which] = file ? from_file(file, len, want) : 0;
    if (!made[which]) made[which] = plain(which);
    free(file);
    free(dpi);
    free(size);
    free(theme);
    return made[which];
}

// The desktop has another theme now, or another size.
void bloodcast_x_pointers_changed(void) {
    for (size_t i = 0; i < COUNT; i++) if (made[i]) xcb_free_cursor(bloodcast_x(), made[i]), made[i] = 0;
}
