#include "behind.h"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XShm.h>
#include <dlfcn.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/shm.h>

#define X_CALLS(X) X(XOpenDisplay) X(XQueryExtension) X(XGetVisualInfo) X(XFree) X(XGetImage) X(XSync) X(XSetErrorHandler) X(XGetWindowAttributes)
#define EXT_CALLS(X) X(XShmQueryExtension) X(XShmCreateImage) X(XShmAttach) X(XShmDetach) X(XShmGetImage)
#define CALL(name) static typeof(&name) p_##name;
X_CALLS(CALL) EXT_CALLS(CALL)
#undef CALL

static Display *g_display;
static bool     g_shares; // whether the server can write into our memory
static bool     g_nested; // XWayland, which can't see the windows of others
static bool     g_failed;

static bool open_libraries(void) {
    static int open;
    if (open) return open > 0;
    open = -1;
    void *x = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL), *ext = dlopen("libXext.so.6", RTLD_NOW | RTLD_LOCAL);
#define FROM_X(name) if (!(p_##name = (typeof(&name))(x ? dlsym(x, #name) : NULL))) return false;
#define FROM_EXT(name) p_##name = (typeof(&name))(ext ? dlsym(ext, #name) : NULL); shares = shares && p_##name;
    bool shares = true;
    X_CALLS(FROM_X) EXT_CALLS(FROM_EXT)
    g_shares = shares;
    open = 1;
    return true;
}

// It stays open, as the graphics driver keeps hold of it.
void *bloodcast_x11_display(void) {
    if (g_display || !open_libraries() || !(g_display = p_XOpenDisplay(NULL))) return g_display;
    int op, event, error;
    g_nested = p_XQueryExtension(g_display, "XWAYLAND", &op, &event, &error);
    g_shares = g_shares && p_XShmQueryExtension(g_display);
    return g_display;
}

int bloodcast_x11_depth(void *display, unsigned visual) {
    XVisualInfo like = {.visualid = visual};
    int n = 0;
    XVisualInfo *found = p_XGetVisualInfo(display, VisualIDMask, &like, &n);
    int depth = found && n ? found->depth : 0;
    if (found) p_XFree(found);
    return depth;
}

void bloodcast_x11_size(int *w, int *h) {
    XWindowAttributes root;
    *w = *h = 0;
    // `DisplayWidth` stays what it was when a screen is added.
    if (bloodcast_x11_display() && p_XGetWindowAttributes(g_display, DefaultRootWindow(g_display), &root)) { *w = root.width; *h = root.height; }
}

bool bloodcast_x11_sees(void) { return bloodcast_x11_display() && !g_nested; }

static int note(Display *d, XErrorEvent *e) { (void)d; (void)e; g_failed = true; return 0; }

static bool readable(const XImage *i) {
    return i->bits_per_pixel == 32 && i->byte_order == LSBFirst && i->green_mask == 0xFF00 && (i->red_mask == 0xFF0000 || i->red_mask == 0xFF);
}

// One pixel out of `step` by `step` of them.
static void shrink(const XImage *i, int rows, int step, int w, uint8_t *to) {
    for (int y = 0; y + step <= rows; y += step, to += (size_t)w * 4) {
        if (step == 1) { memcpy(to, i->data + (size_t)y * (size_t)i->bytes_per_line, (size_t)w * 4); continue; }
        for (int x = 0; x < w; x++) {
            unsigned sum[3] = {0};
            for (int j = 0; j < step; j++) {
                const uint8_t *p = (const uint8_t *)i->data + (size_t)(y + j) * (size_t)i->bytes_per_line + (size_t)(x * step) * 4;
                for (int k = 0; k < step; k++, p += 4) { sum[0] += p[0]; sum[1] += p[1]; sum[2] += p[2]; }
            }
            for (int c = 0; c < 3; c++) to[x * 4 + c] = (uint8_t)(sum[c] / (unsigned)(step * step));
        }
    }
}

typedef struct { int x, y, w, h, step; } Part; // a part of the screen in its pixels, and how many make one

// `band` rows at a time through memory that the server writes into.
static bool take_shared(Window root, Part p, int band, uint8_t *to, bool *bgr) {
    XWindowAttributes a;
    if (!g_shares || !p_XGetWindowAttributes(g_display, root, &a)) return false;
    XShmSegmentInfo memory = {.shmid = -1};
    XImage *i = p_XShmCreateImage(g_display, a.visual, (unsigned)a.depth, ZPixmap, NULL, &memory, (unsigned)p.w, (unsigned)band);
    if (!i) return false;
    bool good = false;
    if (readable(i)) memory.shmid = shmget(IPC_PRIVATE, (size_t)i->bytes_per_line * (size_t)band, IPC_CREAT | 0600);
    if (memory.shmid >= 0) {
        memory.shmaddr = i->data = shmat(memory.shmid, NULL, 0);
        if (memory.shmaddr != (char *)-1) {
            p_XShmAttach(g_display, &memory);
            p_XSync(g_display, False);
            good = !g_failed;
            // The last band goes over some of the one before, as an image can't be cut shorter.
            for (int y = 0; good && y < p.h; y += band) {
                int from = y + band > p.h ? p.h - band : y;
                good = p_XShmGetImage(g_display, root, i, p.x, p.y + from, AllPlanes) && !g_failed;
                if (good) shrink(i, band, p.step, p.w / p.step, to + (size_t)(from / p.step) * (size_t)(p.w / p.step) * 4);
            }
            *bgr = i->red_mask == 0xFF0000;
            p_XShmDetach(g_display, &memory);
            p_XSync(g_display, False);
            shmdt(memory.shmaddr);
        }
        shmctl(memory.shmid, IPC_RMID, NULL);
    }
    i->data = NULL;
    XDestroyImage(i);
    return good;
}

static bool take_sent(Window root, Part p, int band, uint8_t *to, bool *bgr) {
    bool good = true;
    for (int y = 0; good && y < p.h; y += band) {
        int rows = y + band > p.h ? p.h - y : band;
        XImage *i = p_XGetImage(g_display, root, p.x, p.y + y, (unsigned)p.w, (unsigned)rows, AllPlanes, ZPixmap);
        good = i && !g_failed && readable(i);
        if (good) { shrink(i, rows, p.step, p.w / p.step, to + (size_t)(y / p.step) * (size_t)(p.w / p.step) * 4); *bgr = i->red_mask == 0xFF0000; }
        if (i) XDestroyImage(i);
    }
    return good;
}

bool bloodcast_x11_take(const BehindPlace *at, BehindPicture *out, uint8_t **own) {
    int all_w, all_h;
    if (!bloodcast_x11_sees()) return false;
    bloodcast_x11_size(&all_w, &all_h);
    float w_px = at->w * at->scale, h_px = at->h * at->scale, m = at->margin * at->scale;
    float left = at->x <= UNTOLD ? ((float)all_w - w_px) / 2.0f : at->x, top = at->y <= UNTOLD ? ((float)all_h - h_px) / 2.0f : at->y;
    int x = (int)fmaxf(left - m, 0.0f), y = (int)fmaxf(top - m, 0.0f);
    Part p = {x, y, (int)fminf(left + w_px + m, (float)all_w) - x, (int)fminf(top + h_px + m, (float)all_h) - y, 1};
    int band = p.h;
    if (at->roams) {
        // All of the screen, with half a pixel for each point. What is that large gets blurred far more.
        int step = (int)fmaxf(roundf(2.0f * at->scale), 1.0f);
        p = (Part){0, 0, all_w - all_w % step, all_h - all_h % step, step};
        band = step * 32 < p.h ? step * 32 : p.h;
    }
    if (p.w < 1 || p.h < 1 || !(*own = malloc((size_t)(p.w / p.step) * (size_t)(p.h / p.step) * 4))) return false;
    Window root = DefaultRootWindow(g_display);
    bool bgr = false, good;
    g_failed = false;
    XErrorHandler before = p_XSetErrorHandler(note);
    good = take_shared(root, p, band, *own, &bgr);
    g_failed = false;
    good = good || take_sent(root, p, band, *own, &bgr);
    p_XSetErrorHandler(before);
    if (!good) { free(*own); *own = NULL; return false; }
    float less = 1.0f / (float)p.step;
    *out = (BehindPicture){.pixels = *own, .w = p.w / p.step, .h = p.h / p.step, .bgr = bgr, .x = (left - (float)p.x) * less, .y = (top - (float)p.y) * less,
        .scale = at->scale * less, .left = (float)p.x * less, .top = (float)p.y * less};
    return true;
}
