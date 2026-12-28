// Pictures of the screen on Wayland, from the compositors that offer wlr-screencopy: Sway, Hyprland, niri, river,
// labwc, Wayfire and more.
#define _GNU_SOURCE
#include "behind.h"
#include <dlfcn.h>
#include <math.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client-core.h>

// The app may be on X11, so the library is opened and not linked.
#define WL_CALLS(X) X(wl_proxy_marshal_flags) X(wl_proxy_add_listener) X(wl_proxy_destroy) X(wl_proxy_get_version) X(wl_proxy_create_wrapper) \
    X(wl_proxy_wrapper_destroy) X(wl_proxy_set_queue) X(wl_proxy_get_user_data) X(wl_proxy_set_user_data) X(wl_display_create_queue) X(wl_event_queue_destroy) \
    X(wl_display_roundtrip_queue) X(wl_display_dispatch_queue_pending) X(wl_display_prepare_read_queue) X(wl_display_read_events) \
    X(wl_display_cancel_read) X(wl_display_flush) X(wl_display_get_fd)
#define CALL(name) static typeof(&name) p_##name;
WL_CALLS(CALL)
#undef CALL
static const struct wl_interface *p_registry, *p_shm, *p_pool, *p_buffer, *p_output;
#define wl_proxy_marshal_flags p_wl_proxy_marshal_flags
#define wl_proxy_add_listener p_wl_proxy_add_listener
#define wl_proxy_destroy p_wl_proxy_destroy
#define wl_proxy_get_version p_wl_proxy_get_version
#define wl_proxy_get_user_data p_wl_proxy_get_user_data
#define wl_proxy_set_user_data p_wl_proxy_set_user_data
#define wl_registry_interface (*p_registry)
#define wl_shm_interface (*p_shm)
#define wl_shm_pool_interface (*p_pool)
#define wl_buffer_interface (*p_buffer)
#define wl_output_interface (*p_output)
#include <wayland-client-protocol.h>

static bool open_library(void) {
    static int open;
    if (open) return open > 0;
    open = -1;
    void *lib = dlopen("libwayland-client.so.0", RTLD_NOW | RTLD_LOCAL);
#define FROM(name) if (!(p_##name = (typeof(p_##name))dlsym(lib, #name))) return false;
    if (!lib) return false;
#undef wl_proxy_marshal_flags
#undef wl_proxy_add_listener
#undef wl_proxy_destroy
#undef wl_proxy_get_version
#undef wl_proxy_get_user_data
#undef wl_proxy_set_user_data
    WL_CALLS(FROM)
    p_registry = dlsym(lib, "wl_registry_interface");
    p_shm = dlsym(lib, "wl_shm_interface");
    p_pool = dlsym(lib, "wl_shm_pool_interface");
    p_buffer = dlsym(lib, "wl_buffer_interface");
    p_output = dlsym(lib, "wl_output_interface");
    if (!p_registry || !p_shm || !p_pool || !p_buffer || !p_output) return false;
    open = 1;
    return true;
}

// --- wlr-screencopy-unstable-v1, the parts used here

static const struct wl_interface *g_types[8]; // NULL: libwayland checks nothing about them
static const struct wl_message g_frame_requests[] = {{"copy", "o", g_types}, {"destroy", "", g_types}};
static const struct wl_message g_frame_events[] = {
    {"buffer", "uuuu", g_types}, {"flags", "u", g_types}, {"ready", "uuu", g_types}, {"failed", "", g_types},
};
static const struct wl_interface g_frame = {"zwlr_screencopy_frame_v1", 1, 2, g_frame_requests, 4, g_frame_events};
static const struct wl_interface *g_new_frame[] = {&g_frame, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
static const struct wl_message g_manager_requests[] = {
    {"capture_output", "nio", g_new_frame}, {"capture_output_region", "nioiiii", g_new_frame}, {"destroy", "", g_types},
};
static const struct wl_interface g_manager = {"zwlr_screencopy_manager_v1", 1, 3, g_manager_requests, 0, NULL};
enum { MANAGER_REGION = 1, FRAME_COPY = 0, FRAME_DESTROY = 1 };

// --- What the compositor has

typedef struct Output {
    struct wl_output *proxy;
    uint32_t id;
    int32_t  w, h, turned;
    char     name[64];
    struct Output *next;
} Output;

struct Seer {
    struct wl_display     *display;
    struct wl_event_queue *queue;
    struct wl_registry    *registry;
    struct wl_shm         *shm;
    struct wl_proxy       *manager;
    Output                *outputs;
};

static void on_geometry(void *data, struct wl_output *o, int32_t x, int32_t y, int32_t mm_w, int32_t mm_h, int32_t sub, const char *make, const char *model, int32_t transform) {
    (void)o; (void)x; (void)y; (void)mm_w; (void)mm_h; (void)sub; (void)make; (void)model;
    ((Output *)data)->turned = transform;
}
static void on_mode(void *data, struct wl_output *o, uint32_t flags, int32_t w, int32_t h, int32_t hz) {
    (void)o; (void)hz;
    if (flags & WL_OUTPUT_MODE_CURRENT) { ((Output *)data)->w = w; ((Output *)data)->h = h; }
}
static void on_done(void *data, struct wl_output *o) { (void)data; (void)o; }
static void on_scale(void *data, struct wl_output *o, int32_t scale) { (void)data; (void)o; (void)scale; }
static void on_name(void *data, struct wl_output *o, const char *name) { (void)o; snprintf(((Output *)data)->name, sizeof ((Output *)data)->name, "%s", name); }
static void on_description(void *data, struct wl_output *o, const char *text) { (void)data; (void)o; (void)text; }
static const struct wl_output_listener g_output_listener = {
    .geometry = on_geometry, .mode = on_mode, .done = on_done, .scale = on_scale, .name = on_name, .description = on_description,
};

static void drop_output(Output *o) {
    p_wl_proxy_destroy((struct wl_proxy *)o->proxy);
    free(o);
}

static void on_global(void *data, struct wl_registry *r, uint32_t id, const char *kind, uint32_t version) {
    Seer *s = data;
#define BIND(interface, most) (void *)p_wl_proxy_marshal_flags((struct wl_proxy *)r, WL_REGISTRY_BIND, interface, version < (most) ? version : (most), 0, \
    id, (interface)->name, version < (most) ? version : (most), NULL)
    if (strcmp(kind, "wl_shm") == 0 && !s->shm) s->shm = BIND(p_shm, 1);
    else if (strcmp(kind, g_manager.name) == 0 && !s->manager) s->manager = BIND(&g_manager, 1);
    else if (strcmp(kind, "wl_output") == 0) {
        Output *o = calloc(1, sizeof *o);
        if (!o) return;
        o->id = id;
        o->proxy = BIND(p_output, 4);
        o->next = s->outputs;
        s->outputs = o;
        p_wl_proxy_add_listener((struct wl_proxy *)o->proxy, (void (**)(void))&g_output_listener, o);
    }
}

static void on_gone(void *data, struct wl_registry *r, uint32_t id) {
    (void)r;
    for (Output **at = &((Seer *)data)->outputs; *at; at = &(*at)->next) {
        if ((*at)->id != id) continue;
        Output *o = *at;
        *at = o->next;
        drop_output(o);
        return;
    }
}
static const struct wl_registry_listener g_registry_listener = {.global = on_global, .global_remove = on_gone};

Seer *bloodcast_wayland_open(void *display) {
    if (!display || !open_library()) return NULL;
    Seer *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->display = display;
    // Its own queue, so that nothing of the app's is handled in here.
    s->queue = p_wl_display_create_queue(display);
    struct wl_proxy *wrapped = s->queue ? p_wl_proxy_create_wrapper(display) : NULL;
    if (wrapped) {
        p_wl_proxy_set_queue(wrapped, s->queue);
        s->registry = (struct wl_registry *)p_wl_proxy_marshal_flags(wrapped, WL_DISPLAY_GET_REGISTRY, p_registry, p_wl_proxy_get_version(wrapped), 0, NULL);
        p_wl_proxy_wrapper_destroy(wrapped);
    }
    if (s->registry) p_wl_proxy_add_listener((struct wl_proxy *)s->registry, (void (**)(void))&g_registry_listener, s);
    if (!s->registry || p_wl_display_roundtrip_queue(display, s->queue) < 0 || p_wl_display_roundtrip_queue(display, s->queue) < 0) {
        bloodcast_wayland_close(s);
        return NULL;
    }
    return s;
}

void bloodcast_wayland_close(Seer *s) {
    if (!s) return;
    while (s->outputs) {
        Output *o = s->outputs;
        s->outputs = o->next;
        drop_output(o);
    }
    if (s->manager) p_wl_proxy_destroy(s->manager);
    if (s->shm) p_wl_proxy_destroy((struct wl_proxy *)s->shm);
    if (s->registry) p_wl_proxy_destroy((struct wl_proxy *)s->registry);
    if (s->queue) p_wl_event_queue_destroy(s->queue);
    free(s);
}

static Output *output_named(Seer *s, const char *name) {
    for (Output *o = s->outputs; o; o = o->next) if (name[0] && strcmp(o->name, name) == 0) return o;
    // Which one it will be on is not known. With one there is no question.
    return s->outputs && !s->outputs->next ? s->outputs : NULL;
}

bool bloodcast_wayland_size(Seer *s, const char *output, int *w, int *h) {
    if (!s) return false;
    p_wl_display_dispatch_queue_pending(s->display, s->queue);
    Output *o = output_named(s, output);
    if (!o) o = s->outputs;
    if (!o || o->w < 1 || o->h < 1) return false;
    *w = o->turned & 1 ? o->h : o->w;
    *h = o->turned & 1 ? o->w : o->h;
    return true;
}

// --- One picture

typedef struct {
    uint32_t format, w, h, stride, flags;
    bool     told, ready, failed;
} Shot;

static void on_buffer(void *data, struct wl_proxy *f, uint32_t format, uint32_t w, uint32_t h, uint32_t stride) {
    (void)f;
    Shot *shot = data;
    shot->format = format; shot->w = w; shot->h = h; shot->stride = stride;
    shot->told = true;
}
static void on_flags(void *data, struct wl_proxy *f, uint32_t flags) { (void)f; ((Shot *)data)->flags = flags; }
static void on_ready(void *data, struct wl_proxy *f, uint32_t hi, uint32_t lo, uint32_t ns) { (void)f; (void)hi; (void)lo; (void)ns; ((Shot *)data)->ready = true; }
static void on_failed(void *data, struct wl_proxy *f) { (void)f; ((Shot *)data)->failed = true; }
static const struct {
    void (*buffer)(void *, struct wl_proxy *, uint32_t, uint32_t, uint32_t, uint32_t);
    void (*flags)(void *, struct wl_proxy *, uint32_t);
    void (*ready)(void *, struct wl_proxy *, uint32_t, uint32_t, uint32_t);
    void (*failed)(void *, struct wl_proxy *);
} g_shot_listener = {on_buffer, on_flags, on_ready, on_failed};

static int64_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

// Handles what comes in on our queue until `*done` or `shot` failed, but not past `until`.
static bool wait_for(Seer *s, const Shot *shot, const bool *done, int64_t until) {
    while (!*done && !shot->failed) {
        if (p_wl_display_prepare_read_queue(s->display, s->queue) != 0) {
            if (p_wl_display_dispatch_queue_pending(s->display, s->queue) < 0) return false;
            continue;
        }
        p_wl_display_flush(s->display);
        int64_t left = until - now_ms();
        struct pollfd fd = {.fd = p_wl_display_get_fd(s->display), .events = POLLIN};
        if (left <= 0 || poll(&fd, 1, (int)left) <= 0) { p_wl_display_cancel_read(s->display); return false; }
        if (p_wl_display_read_events(s->display) < 0 || p_wl_display_dispatch_queue_pending(s->display, s->queue) < 0) return false;
    }
    return *done;
}

// Two screen frames at 60 Hz. The window waits for this, so a compositor that needs longer gets no more.
#define PATIENCE_MS 34

bool bloodcast_wayland_sees(const Seer *s) { return s && s->manager && s->shm; }

bool bloodcast_wayland_take(Seer *s, const BehindPlace *at, BehindPicture *out, uint8_t **own) {
    if (!bloodcast_wayland_sees(s)) return false;
    int64_t until = now_ms() + PATIENCE_MS;
    p_wl_display_dispatch_queue_pending(s->display, s->queue);
    Output *o = output_named(s, at->output);
    if (!o || o->turned || o->w < 1) return false; // a turned screen comes turned
    float all_w = (float)o->w / at->scale, all_h = (float)o->h / at->scale;
    float left = at->x <= UNTOLD ? (all_w - at->w) / 2.0f : at->x, top = at->y <= UNTOLD ? (all_h - at->h) / 2.0f : at->y;
    // The compositor is asked in its own points, and says no to one too many.
    float by = at->shrink, most_w = floorf(all_w * by + 0.01f), most_h = floorf(all_h * by + 0.01f);
    int x = (int)floorf(fmaxf(left - at->margin, 0.0f) * by), y = (int)floorf(fmaxf(top - at->margin, 0.0f) * by);
    int w = (int)fminf(ceilf((left + at->w + at->margin) * by), most_w) - x, h = (int)fminf(ceilf((top + at->h + at->margin) * by), most_h) - y;
    if (w < 1 || h < 1) return false;

    Shot shot = {0};
    struct wl_proxy *frame = p_wl_proxy_marshal_flags(s->manager, MANAGER_REGION, &g_frame, 1, 0, NULL, 0, o->proxy, x, y, w, h);
    if (!frame) return false;
    p_wl_proxy_add_listener(frame, (void (**)(void))&g_shot_listener, &shot);
    bool bgr = false;
    if (wait_for(s, &shot, &shot.told, until) && shot.w && shot.h && shot.w <= 16384 && shot.h <= 16384 && shot.stride == shot.w * 4) {
        bgr = shot.format == WL_SHM_FORMAT_XRGB8888 || shot.format == WL_SHM_FORMAT_ARGB8888;
        bool known = bgr || shot.format == WL_SHM_FORMAT_XBGR8888 || shot.format == WL_SHM_FORMAT_ABGR8888;
        size_t size = (size_t)shot.stride * shot.h;
        int fd = known ? memfd_create("bloodcast", MFD_CLOEXEC) : -1;
        void *pixels = fd >= 0 && ftruncate(fd, (off_t)size) == 0 ? mmap(NULL, size, PROT_READ, MAP_SHARED, fd, 0) : MAP_FAILED;
        if (pixels != MAP_FAILED) {
            struct wl_shm_pool *pool = (struct wl_shm_pool *)p_wl_proxy_marshal_flags((struct wl_proxy *)s->shm, WL_SHM_CREATE_POOL, p_pool, 1, 0, NULL, fd, (int32_t)size);
            struct wl_proxy *buffer = p_wl_proxy_marshal_flags((struct wl_proxy *)pool, WL_SHM_POOL_CREATE_BUFFER, p_buffer, 1, 0, NULL, 0,
                (int32_t)shot.w, (int32_t)shot.h, (int32_t)shot.stride, shot.format);
            p_wl_proxy_marshal_flags(frame, FRAME_COPY, NULL, 1, 0, buffer);
            if (wait_for(s, &shot, &shot.ready, until) && (*own = malloc(size))) {
                for (uint32_t row = 0; row < shot.h; row++) {
                    memcpy(*own + (size_t)row * shot.stride, (const uint8_t *)pixels + (size_t)(shot.flags & 1 ? shot.h - 1 - row : row) * shot.stride, shot.stride);
                }
            }
            p_wl_proxy_marshal_flags(buffer, WL_BUFFER_DESTROY, NULL, 1, WL_MARSHAL_FLAG_DESTROY);
            p_wl_proxy_marshal_flags((struct wl_proxy *)pool, WL_SHM_POOL_DESTROY, NULL, 1, WL_MARSHAL_FLAG_DESTROY);
            munmap(pixels, size);
        }
        if (fd >= 0) close(fd);
    }
    // Without this a late picture could have the window itself in it.
    p_wl_proxy_marshal_flags(frame, FRAME_DESTROY, NULL, 1, WL_MARSHAL_FLAG_DESTROY);
    p_wl_display_flush(s->display);
    float scale = (float)shot.w / (float)w;
    if (*own) *out = (BehindPicture){.pixels = *own, .w = (int)shot.w, .h = (int)shot.h, .bgr = bgr, .x = (left * by - (float)x) * scale, .y = (top * by - (float)y) * scale, .scale = scale * by, .left = (float)x * scale, .top = (float)y * scale};
    return *own;
}
