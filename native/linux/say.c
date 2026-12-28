// A small message at the bottom of the display, for desktops that show no notifications. A process beside Bloodcast shows
// it, without taking the keyboard or clicks, and ends with it, so that nothing of it stays in memory.
#include "window.h"
#include "text.h"
#include "wayland-protocols.h"
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <xcb/xfixes.h>

extern char **environ;

// --- In Bloodcast

static pid_t saying;
static int ends_with; // what it closes when it ends

static void ended(void *unused) {
    (void)unused;
    bloodcast_unwatch(ends_with);
    close(ends_with);
    while (waitpid(saying, NULL, 0) < 0 && errno == EINTR) {}
    saying = 0;
}

// The palette is about to be shown, which tells the same.
void bloodcast_arrive(void) {
    if (!saying) return;
    kill(saying, SIGKILL);
    ended(NULL);
}

void bloodcast_say(const char *text, int32_t ms) {
    bloodcast_arrive();
    int ends[2];
    if (pipe2(ends, O_CLOEXEC)) return;
    char for_ms[16], *argv[] = { "bloodcast", "--say", for_ms, NULL };
    snprintf(for_ms, sizeof for_ms, "%d", ms);
    // Others may read a program's arguments, but not this.
    setenv("BLOODCAST_SAYS", text, 1);
    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_adddup2(&files, ends[1], STDOUT_FILENO);
    bool ok = posix_spawn(&saying, "/proc/self/exe", &files, NULL, argv, environ) == 0;
    posix_spawn_file_actions_destroy(&files);
    unsetenv("BLOODCAST_SAYS");
    close(ends[1]);
    ends_with = ends[0];
    if (ok) bloodcast_watch(ends_with, ended, NULL);
    else close(ends_with), saying = 0;
}

// --- In the process beside it: what it looks like

#define ACROSS 16
#define DOWN 10
#define WIDEST 480
#define FROM_BOTTOM 80
#define FACE 1 // medium
#define SIZE_16 (13 * 16)

typedef struct { int32_t w, h; uint32_t *argb; } Picture; // premultiplied

static void blend(uint32_t *under, uint32_t r, uint32_t g, uint32_t b, uint32_t a) {
    uint32_t was = *under, keep = 255 - a, now = 0;
    const uint32_t over[4] = { b, g, r, a };
    for (int i = 0; i < 4; i++) now |= (over[i] + ((was >> i * 8 & 255) * keep + 127) / 255) << i * 8;
    *under = now;
}

static void put_glyph(Picture *p, const Shaped *g, float *pen, int32_t base) {
    float at = *pen + g->dx;
    int32_t x = (int32_t)floorf(at);
    Raster r;
    uint32_t quarter = bloodcast_text_large(g->font) ? 0 : (uint32_t)((at - (float)x) * 4);
    *pen += g->adv;
    if (!bloodcast_text_raster(g->font, g->gid, quarter, false, &r)) return;
    for (uint32_t row = 0; row < r.h; row++) for (uint32_t col = 0; col < r.w; col++) {
        int32_t px = x + r.left + (int32_t)col, py = base - (int32_t)lroundf(g->dy) - r.top + (int32_t)row;
        if (px < 0 || py < 0 || px >= p->w || py >= p->h) continue;
        const uint8_t *from = r.pixels + (row * r.w + col) * (r.color ? 4 : 1);
        if (r.color) blend(&p->argb[py * p->w + px], from[0], from[1], from[2], from[3]);
        else {
            uint32_t a = *from * 235u / 255;
            blend(&p->argb[py * p->w + px], a, a, a, a);
        }
    }
}

// How much of a pixel is inside of the pill that lies `in` pixels within the picture.
static float inside(const Picture *p, int32_t x, int32_t y, float in) {
    float r = (float)p->h / 2 - in, cx = (float)x + 0.5f, cy = (float)y + 0.5f - (float)p->h / 2, middle = (float)p->h / 2;
    float dx = cx < middle ? middle - cx : cx > (float)p->w - middle ? cx - ((float)p->w - middle) : 0;
    float cover = r - sqrtf(dx * dx + cy * cy) + 0.5f;
    return cover < 0 ? 0 : cover > 1 ? 1 : cover;
}

static Picture draw(const char *text, float scale) {
    uint32_t count = 0;
    float width = 0, room = WIDEST * scale;
    FontMetrics m;
    Shaped *all = NULL, dots = {};
    if (!bloodcast_text_font(FACE, SIZE_16, scale, &m)) return (Picture){};
    const Shaped *made = bloodcast_text_shape(FACE, SIZE_16, scale, (const uint8_t *)text, (uint32_t)strlen(text), &count, &width);
    if (made && count) all = malloc(count * sizeof *all);
    if (!all) return (Picture){};
    memcpy(all, made, count * sizeof *all);
    bool cut = width > room && bloodcast_text_ellipsis(FACE, SIZE_16, scale, &dots);
    while (cut && count && width + dots.adv > room) width -= all[--count].adv;
    if (cut) width += dots.adv;
    Picture p = { (int32_t)ceilf(width + 2 * ACROSS * scale), (int32_t)ceilf(m.line + 2 * DOWN * scale), NULL };
    p.argb = calloc((size_t)p.w * (size_t)p.h, 4);
    if (!p.argb) return free(all), p;
    float edge = scale < 1.5f ? 1 : roundf(scale);
    for (int32_t y = 0; y < p.h; y++) for (int32_t x = 0; x < p.w; x++) {
        float whole = inside(&p, x, y, 0), core = inside(&p, x, y, edge);
        uint32_t a = (uint32_t)lroundf(whole * 240), grey = (uint32_t)lroundf(whole * 26 + (whole - core) * 34);
        p.argb[y * p.w + x] = a << 24 | grey << 16 | grey << 8 | grey;
    }
    float pen = roundf(ACROSS * scale);
    int32_t base = (int32_t)lroundf(DOWN * scale + (m.line - m.ascent - m.descent) / 2 + m.ascent);
    for (uint32_t i = 0; i < count; i++) put_glyph(&p, &all[i], &pen, base);
    if (cut) put_glyph(&p, &dots, &pen, base);
    free(all);
    return p;
}

// --- On Wayland

static const char *said;
static struct wl_surface *surface;
static struct wp_viewport *viewport;
static struct wl_shm *shm;
static struct zwlr_layer_surface_v1 *layer;
static float drawn_at;
static bool ready, gone;

static void on_released(void *data, struct wl_buffer *buffer) { (void)data, wl_buffer_destroy(buffer); }
static const struct wl_buffer_listener buffer_events = { on_released };

static void show_at(float scale) {
    Picture p = draw(said, scale);
    size_t size = (size_t)p.w * (size_t)p.h * 4;
    int fd = p.argb ? memfd_create("bloodcast-says", MFD_CLOEXEC) : -1;
    if (fd < 0 || write(fd, p.argb, size) != (ssize_t)size) return;
    struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, (int32_t)size);
    struct wl_buffer *buffer = wl_shm_pool_create_buffer(pool, 0, p.w, p.h, p.w * 4, WL_SHM_FORMAT_ARGB8888);
    wl_buffer_add_listener(buffer, &buffer_events, NULL);
    wl_shm_pool_destroy(pool);
    close(fd);
    int32_t w = (int32_t)lroundf((float)p.w / scale), h = (int32_t)lroundf((float)p.h / scale);
    if (viewport) wp_viewport_set_destination(viewport, w, h);
    zwlr_layer_surface_v1_set_size(layer, (uint32_t)w, (uint32_t)h);
    if (ready) {
        wl_surface_attach(surface, buffer, 0, 0);
        wl_surface_damage_buffer(surface, 0, 0, p.w, p.h);
    } else wl_buffer_destroy(buffer);
    wl_surface_commit(surface);
    drawn_at = scale;
    free(p.argb);
}

static void on_configure(void *data, struct zwlr_layer_surface_v1 *of, uint32_t at, uint32_t w, uint32_t h) {
    (void)data, (void)w, (void)h;
    zwlr_layer_surface_v1_ack_configure(of, at);
    if (ready) return;
    ready = true;
    show_at(drawn_at);
}
static void on_closed(void *data, struct zwlr_layer_surface_v1 *of) { (void)data, (void)of, gone = true; }
static const struct zwlr_layer_surface_v1_listener layer_events = { on_configure, on_closed };

static void on_fraction(void *data, struct wp_fractional_scale_v1 *of, uint32_t scale) {
    (void)data, (void)of;
    if (viewport && (float)scale / 120 != drawn_at) show_at((float)scale / 120);
}
static const struct wp_fractional_scale_v1_listener fraction_events = { on_fraction };

static bool say_on_wayland(void) {
    struct zwlr_layer_shell_v1 *shell = bloodcast_wl_bind(&zwlr_layer_shell_v1_interface, 1);
    struct wl_compositor *compositor = bloodcast_wl_bind(&wl_compositor_interface, 4);
    struct wp_viewporter *viewporter = bloodcast_wl_bind(&wp_viewporter_interface, 1);
    struct wp_fractional_scale_manager_v1 *fractions = bloodcast_wl_bind(&wp_fractional_scale_manager_v1_interface, 1);
    shm = bloodcast_wl_bind(&wl_shm_interface, 1);
    if (!shell || !compositor || !shm) return false;
    surface = wl_compositor_create_surface(compositor);
    layer = zwlr_layer_shell_v1_get_layer_surface(shell, surface, NULL, ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "bloodcast-says");
    zwlr_layer_surface_v1_add_listener(layer, &layer_events, NULL);
    zwlr_layer_surface_v1_set_anchor(layer, ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM);
    zwlr_layer_surface_v1_set_margin(layer, 0, 0, FROM_BOTTOM, 0);
    // Clicks go through it.
    struct wl_region *nothing = wl_compositor_create_region(compositor);
    wl_surface_set_input_region(surface, nothing);
    wl_region_destroy(nothing);
    if (viewporter && fractions) {
        viewport = wp_viewporter_get_viewport(viewporter, surface);
        wp_fractional_scale_v1_add_listener(wp_fractional_scale_manager_v1_get_fractional_scale(fractions, surface), &fraction_events, NULL);
    }
    show_at(1);
    return drawn_at != 0;
}

// --- On X11

static bool say_on_x(void) {
    xcb_connection_t *x = bloodcast_x();
    float scale;
    xcb_rectangle_t on;
    xcb_visualid_t visual;
    uint8_t depth;
    if (!x) return false;
    bool clear = bloodcast_x_place(&scale, &on, &visual, &depth);
    Picture p = draw(said, scale);
    if (!p.argb) return false;
    xcb_window_t window = xcb_generate_id(x);
    xcb_colormap_t colors = xcb_generate_id(x);
    xcb_create_colormap(x, XCB_COLORMAP_ALLOC_NONE, colors, bloodcast_x_root(), visual);
    xcb_create_window(x, depth, window, bloodcast_x_root(), (int16_t)(on.x + (on.width - p.w) / 2), (int16_t)(on.y + on.height - p.h - (int32_t)(FROM_BOTTOM * scale)), (uint16_t)p.w, (uint16_t)p.h, 0,
        XCB_WINDOW_CLASS_INPUT_OUTPUT, visual, XCB_CW_BACK_PIXEL | XCB_CW_BORDER_PIXEL | XCB_CW_OVERRIDE_REDIRECT | XCB_CW_COLORMAP, (uint32_t[]){ 0, 0, 1, colors });
    xcb_atom_t kind = bloodcast_x_atom("_NET_WM_WINDOW_TYPE_NOTIFICATION");
    xcb_change_property(x, XCB_PROP_MODE_REPLACE, window, bloodcast_x_atom("_NET_WM_WINDOW_TYPE"), XCB_ATOM_ATOM, 32, 1, &kind);
    // Clicks go through it. Where windows can't be see-through, its corners are cut off.
    xcb_xfixes_region_t region = xcb_generate_id(x);
    xcb_xfixes_create_region(x, region, 0, NULL);
    xcb_xfixes_set_window_shape_region(x, window, XCB_SHAPE_SK_INPUT, 0, 0, region);
    xcb_rectangle_t *rows = clear ? NULL : calloc((size_t)p.h, sizeof *rows);
    for (int32_t y = 0; rows && y < p.h; y++) {
        int32_t first = 0;
        while (first < p.w / 2 && p.argb[y * p.w + first] >> 24 < 120) first++;
        rows[y] = (xcb_rectangle_t){ (int16_t)first, (int16_t)y, (uint16_t)(p.w - 2 * first), 1 };
    }
    if (rows) {
        xcb_xfixes_set_region(x, region, (uint32_t)p.h, rows);
        xcb_xfixes_set_window_shape_region(x, window, XCB_SHAPE_SK_BOUNDING, 0, 0, region);
    }
    // What the server keeps behind the window it draws again by itself.
    xcb_pixmap_t back = xcb_generate_id(x);
    xcb_gcontext_t with = xcb_generate_id(x);
    xcb_create_pixmap(x, depth, back, window, (uint16_t)p.w, (uint16_t)p.h);
    xcb_create_gc(x, with, back, 0, NULL);
    for (int32_t y = 0; y < p.h; y++) xcb_put_image(x, XCB_IMAGE_FORMAT_Z_PIXMAP, back, with, (uint16_t)p.w, 1, 0, (int16_t)y, 0, depth, (uint32_t)p.w * 4, (const uint8_t *)(p.argb + y * p.w));
    xcb_change_window_attributes(x, window, XCB_CW_BACK_PIXMAP, &back);
    xcb_map_window(x, window);
    xcb_configure_window(x, window, XCB_CONFIG_WINDOW_STACK_MODE, (uint32_t[]){ XCB_STACK_MODE_ABOVE });
    xcb_flush(x);
    free(rows), free(p.argb);
    return true;
}

// Whether this process was started to say something. If so, it has done so when this returns.
bool bloodcast_said(void) {
    if (!bloodcast_started_as("--say")) return false;
    said = getenv("BLOODCAST_SAYS");
    if (!said || !*said || !bloodcast_word(2) || (!say_on_wayland() && !say_on_x())) return true;
    uint64_t end = bloodcast_now_ns() + strtoull(bloodcast_word(2), NULL, 10) * 1000000;
    for (uint64_t now; !gone && (now = bloodcast_now_ns()) < end;) bloodcast_pump((uint32_t)((end - now) / 1000000) + 1);
    return true;
}
