// Decodes pictures, in a process beside Bloodcast that ends when it has nothing more to do.
#include "icons.h"
#include "desktop.h"
#include "window.h"
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

typedef struct { PictureBox box; uint32_t path, bytes; } Ask;

static bool send_all(int fd, const void *bytes, size_t len) {
    for (const uint8_t *at = bytes; len;) {
        ssize_t n = send(fd, at, len, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        at += n, len -= (size_t)n;
    }
    return true;
}

static bool take_all(int fd, void *bytes, size_t len) {
    for (uint8_t *at = bytes; len;) {
        ssize_t n = read(fd, at, len);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        at += n, len -= (size_t)n;
    }
    return true;
}

// --- In Bloodcast

typedef struct Work {
    Ask ask;
    char *path;
    uint8_t *bytes;
    void (*done)(void *, const uint8_t *);
    void *data;
    bool again;
    struct Work *next;
} Work;

typedef struct { int fd; pid_t pid; Work *work; uint8_t *got; size_t have; uint8_t is; } Helper;
static Helper helpers[4];
static Work *waiting;

static void give_work(void);

static void finish(Work *w, const uint8_t *rgba) {
    w->done(w->data, rgba);
    free(w->path), free(w->bytes), free(w);
}

static void end_helper(Helper *h) {
    bloodcast_unwatch(h->fd);
    close(h->fd);
    // One that hangs in a file would never notice.
    kill(h->pid, SIGKILL);
    waitpid(h->pid, NULL, 0);
    Work *w = h->work;
    free(h->got);
    *h = (Helper){ .fd = -1 };
    if (!w) return;
    // It may have ended because it had nothing to do, just as this came.
    if (w->again) return finish(w, NULL);
    w->again = true;
    w->next = waiting;
    waiting = w;
}

static void helper_said(void *data) {
    Helper *h = data;
    size_t need = h->work ? (size_t)h->work->ask.box.w * h->work->ask.box.h * 4 : 0;
    if (!h->have) {
        // First, whether there is a picture.
        if (!h->work || read(h->fd, &h->is, 1) != 1) return end_helper(h), give_work();
        h->got = h->is ? malloc(need) : NULL;
        h->have = 1;
        if (h->is && !h->got) return end_helper(h), give_work();
        if (h->is) return;
    } else {
        ssize_t n = recv(h->fd, h->got + h->have - 1, need - (h->have - 1), MSG_DONTWAIT);
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
        if (n <= 0) return end_helper(h), give_work();
        h->have += (size_t)n;
        if (h->have - 1 < need) return;
    }
    Work *w = h->work;
    uint8_t *got = h->got;
    h->work = NULL, h->got = NULL, h->have = 0;
    finish(w, got);
    free(got);
    give_work();
}

// Whether this program was started to be a helper. One never starts others, or there would be no end to them.
static bool is_helper(void) { return bloodcast_started_as("--pictures"); }

static bool start_helper(Helper *h) {
    int ends[2];
    if (is_helper() || socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, ends)) return false;
    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_adddup2(&files, ends[1], 0);
    char *argv[] = { "bloodcast", "--pictures", NULL };
    bool ok = posix_spawn(&h->pid, "/proc/self/exe", &files, NULL, argv, environ) == 0;
    posix_spawn_file_actions_destroy(&files);
    close(ends[1]);
    if (!ok) return close(ends[0]), false;
    h->fd = ends[0];
    bloodcast_watch(h->fd, helper_said, h);
    return true;
}

static void give_work(void) {
    for (int i = 0; i < 4 && waiting; i++) {
        Helper *h = &helpers[i];
        if (h->work) continue;
        if (!h->pid && !start_helper(h)) continue;
        Work *w = waiting;
        waiting = w->next;
        h->work = w;
        if (!send_all(h->fd, &w->ask, sizeof w->ask) || !send_all(h->fd, w->path ?: "", w->ask.path) || !send_all(h->fd, w->bytes, w->ask.bytes)) {
            end_helper(h);
            i--;
        }
    }
    bool any = false;
    for (int i = 0; i < 4; i++) any |= helpers[i].work != NULL;
    if (!any) bloodcast_pictures_drop();
}

static void begin(void *unused) { (void)unused, give_work(); }

void bloodcast_picture_ask(PictureBox box, const char *path, const uint8_t *bytes, size_t len, void (*done)(void *, const uint8_t *), void *data) {
    Work *w = calloc(1, sizeof *w), **last = &waiting;
    if (!w) abort();
    *w = (Work){ .ask = { box, path ? (uint32_t)strlen(path) : 0, path ? 0 : (uint32_t)len }, .path = path ? strdup(path) : NULL, .done = done, .data = data };
    if (!path && len && (w->bytes = malloc(len))) memcpy(w->bytes, bytes, len);
    while (*last) last = &(*last)->next;
    *last = w;
    bloodcast_on_main(begin, NULL);
}

void bloodcast_pictures_drop(void) {
    Work *all = waiting;
    waiting = NULL;
    while (all) {
        Work *next = all->next;
        finish(all, NULL);
        all = next;
    }
}

// --- In the helper. The libraries are those that draw the icons of nearly every other app.

typedef struct Pixbuf Pixbuf;
typedef struct { double x, y, w, h; } Rect;

static struct {
    Pixbuf *(*at_scale)(const char *, int, int, int, void **);
    void *(*info)(const char *, int *, int *);
    Pixbuf *(*upright)(Pixbuf *);
    int (*width)(const Pixbuf *), (*height)(const Pixbuf *), (*row)(const Pixbuf *), (*parts)(const Pixbuf *);
    const uint8_t *(*pixels)(const Pixbuf *);
    void (*unref)(void *);
    char *(*sum)(int, const char *, ssize_t);
} pix;

static struct {
    void *(*open)(const char *, void **);
    int (*size)(void *, double *, double *);
    int (*draw)(void *, void *, const Rect *, void **);
    void *(*surface)(int, int, int), *(*create)(void *);
    void (*flush)(void *);
    uint8_t *(*data)(void *);
    int (*stride)(void *);
} svg;

static void *from(void *library, const char *name) { return library ? dlsym(library, name) : NULL; }

static bool load_pix(void) {
    static int ok = -1;
    if (ok >= 0) return ok;
    void *l = dlopen("libgdk_pixbuf-2.0.so.0", RTLD_NOW | RTLD_LOCAL);
    pix.at_scale = from(l, "gdk_pixbuf_new_from_file_at_scale"), pix.info = from(l, "gdk_pixbuf_get_file_info");
    pix.upright = from(l, "gdk_pixbuf_apply_embedded_orientation"), pix.pixels = from(l, "gdk_pixbuf_get_pixels");
    pix.width = from(l, "gdk_pixbuf_get_width"), pix.height = from(l, "gdk_pixbuf_get_height");
    pix.row = from(l, "gdk_pixbuf_get_rowstride"), pix.parts = from(l, "gdk_pixbuf_get_n_channels");
    // These come with it.
    pix.unref = from(l, "g_object_unref"), pix.sum = from(l, "g_compute_checksum_for_string");
    ok = pix.at_scale && pix.info && pix.upright && pix.pixels && pix.width && pix.height && pix.row && pix.parts && pix.unref && pix.sum;
    if (!ok) fprintf(stderr, "bloodcast: no pictures without gdk-pixbuf\n");
    return ok;
}

static bool load_svg(void) {
    static int ok = -1;
    if (ok >= 0) return ok;
    void *l = dlopen("librsvg-2.so.2", RTLD_NOW | RTLD_LOCAL), *c = dlopen("libcairo.so.2", RTLD_NOW | RTLD_LOCAL);
    svg.open = from(l, "rsvg_handle_new_from_file"), svg.size = from(l, "rsvg_handle_get_intrinsic_size_in_pixels"), svg.draw = from(l, "rsvg_handle_render_document");
    svg.surface = from(c, "cairo_image_surface_create"), svg.create = from(c, "cairo_create"), svg.flush = from(c, "cairo_surface_flush");
    svg.data = from(c, "cairo_image_surface_get_data"), svg.stride = from(c, "cairo_image_surface_get_stride");
    return ok = svg.open && svg.size && svg.draw && svg.surface && svg.create && svg.flush && svg.data && svg.stride;
}

static bool ends_with(const char *text, const char *end) {
    size_t n = strlen(text), m = strlen(end);
    return n >= m && !strcasecmp(text + n - m, end);
}

// How large a picture of `w` x `h` is in the box.
static void fit(const PictureBox *box, double w, double h, int *out_w, int *out_h) {
    double by = fmin(box->w / w, box->h / h);
    if (box->kind == PICTURE_THUMB) by = fmin(by, box->scale);
    *out_w = (int)fmax(1, round(w * by)), *out_h = (int)fmax(1, round(h * by));
}

static uint8_t *place(const PictureBox *box, int w, int h, uint8_t *out) {
    return out + ((size_t)((int)box->h - h) / 2 * box->w + (size_t)((int)box->w - w) / 2) * 4;
}

static bool draw_svg(const PictureBox *box, const char *path, uint8_t *out, int *w, int *h) {
    void *handle = load_svg() ? svg.open(path, NULL) : NULL;
    if (!handle) return false;
    double sw = 0, sh = 0;
    if (!svg.size(handle, &sw, &sh) || sw <= 0 || sh <= 0) sw = sh = 1;
    // Its own size says nothing about how large it may be.
    PictureBox any = *box;
    any.scale = 1e6f;
    fit(&any, sw, sh, w, h);
    void *surface = svg.surface(0, *w, *h), *c = svg.create(surface);
    if (!svg.draw(handle, c, &(Rect){ 0, 0, *w, *h }, NULL)) return false;
    svg.flush(surface);
    const uint8_t *px = svg.data(surface);
    int stride = svg.stride(surface);
    uint8_t *to = place(box, *w, *h, out);
    for (int y = 0; px && y < *h; y++) {
        const uint32_t *line = (const uint32_t *)(px + (size_t)y * (size_t)stride);
        for (int x = 0; x < *w; x++) {
            uint32_t p = line[x], a = p >> 24;
            uint8_t *q = to + ((size_t)y * box->w + (size_t)x) * 4;
            for (int k = 0; a && k < 3; k++) {
                uint32_t v = ((p >> (16 - 8 * k) & 255) * 255 + a / 2) / a;
                q[k] = (uint8_t)(v > 255 ? 255 : v);
            }
            q[3] = (uint8_t)a;
        }
    }
    return px != NULL;
}

static bool draw_picture(const PictureBox *box, const char *path, uint8_t *out, int *w, int *h) {
    int own_w = 0, own_h = 0;
    if (!load_pix() || !pix.info(path, &own_w, &own_h) || own_w <= 0 || own_h <= 0) return false;
    // One that lies on its side is turned after it was made smaller, so ask for what fits either way.
    int long_ = (int)(box->w > box->h ? box->w : box->h);
    double by = fmin((double)long_ / fmin(own_w, own_h), box->kind == PICTURE_THUMB ? box->scale : 1e6);
    Pixbuf *p = pix.at_scale(path, (int)fmax(1, round(own_w * by)), (int)fmax(1, round(own_h * by)), 0, NULL);
    if (!p) return false;
    p = pix.upright(p);
    int pw = pix.width(p), ph = pix.height(p), row = pix.row(p), parts = pix.parts(p);
    const uint8_t *px = pix.pixels(p);
    PictureBox any = *box;
    any.scale = 1;
    fit(&any, pw, ph, w, h);
    uint8_t *to = place(box, *w, *h, out);
    // The rest of the way down, each pixel the mean of those it covers.
    for (int y = 0; y < *h; y++) {
        double y0 = (double)y * ph / *h, y1 = (double)(y + 1) * ph / *h;
        for (int x = 0; x < *w; x++) {
            double x0 = (double)x * pw / *w, x1 = (double)(x + 1) * pw / *w, sum[4] = {}, all = 0;
            for (int sy = (int)y0; sy < y1 && sy < ph; sy++) {
                for (int sx = (int)x0; sx < x1 && sx < pw; sx++) {
                    const uint8_t *s = px + (size_t)sy * (size_t)row + (size_t)(sx * parts);
                    double part = (fmin(sx + 1, x1) - fmax(sx, x0)) * (fmin(sy + 1, y1) - fmax(sy, y0)), a = parts == 4 ? s[3] : 255;
                    for (int k = 0; k < 3; k++) sum[k] += s[k] * a * part;
                    sum[3] += a * part;
                    all += part;
                }
            }
            uint8_t *q = to + ((size_t)y * box->w + (size_t)x) * 4;
            for (int k = 0; k < 3 && sum[3] > 0; k++) q[k] = (uint8_t)lround(sum[k] / sum[3]);
            q[3] = all > 0 ? (uint8_t)lround(sum[3] / all) : 0;
        }
    }
    pix.unref(p);
    return true;
}

static void round_corners(const PictureBox *box, int w, int h, uint8_t *out) {
    float r = fminf(box->radius, (float)(w < h ? w : h) / 2);
    uint8_t *at = place(box, w, h, out);
    for (int y = 0; r > 0 && y < h; y++) {
        for (int x = 0; x < w; x++) {
            float dx = fmaxf(0, fmaxf(r - (float)x - 0.5f, (float)x + 0.5f - ((float)w - r))), dy = fmaxf(0, fmaxf(r - (float)y - 0.5f, (float)y + 0.5f - ((float)h - r)));
            if (dx == 0 || dy == 0) continue;
            uint8_t *a = &at[((size_t)y * box->w + (size_t)x) * 4 + 3];
            *a = (uint8_t)lroundf((float)*a * fminf(1, fmaxf(0, r + 0.5f - sqrtf(dx * dx + dy * dy))));
        }
    }
}

// The picture that a file manager has made of the file already, to free.
static char *known_thumb(const char *path, const char *uri) {
    static const char *const sizes[] = { "x-large", "xx-large", "large", "normal" };
    char *sum = load_pix() ? pix.sum(0, uri, -1) : NULL, *found = NULL;
    struct stat file, thumb;
    for (int i = 0; sum && !found && i < 4; i++) {
        char *at = bloodcast_format("%s/thumbnails/%s/%s.png", bloodcast_cache_home(), sizes[i], sum);
        if (stat(path, &file) == 0 && stat(at, &thumb) == 0 && thumb.st_mtime >= file.st_mtime) found = at;
        else free(at);
    }
    return found;
}

// Runs the `exec` line of such a program. Returns whether it made `out`.
static bool run_thumbnailer(char *exec, const char *path, const char *uri, const char *out, uint32_t px) {
    char *argv[32], size[12];
    size_t n = 0;
    snprintf(size, sizeof size, "%u", px);
    for (char *word; n < 31 && (word = strsep(&exec, " "));) {
        if (*word) argv[n++] = !strcmp(word, "%i") ? (char *)path : !strcmp(word, "%u") ? (char *)uri : !strcmp(word, "%o") ? (char *)out : !strcmp(word, "%s") ? size : word;
    }
    argv[n] = NULL;
    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    for (int i = 0; i < 3; i++) posix_spawn_file_actions_addopen(&files, i, "/dev/null", O_RDWR, 0);
    pid_t pid = 0;
    int how = 1;
    if (n && posix_spawnp(&pid, argv[0], &files, NULL, argv, environ) == 0) {
        pid_t ended = 0;
        for (int waited = 0; !(ended = waitpid(pid, &how, WNOHANG)) && waited < 10000; waited += 20) usleep(20000);
        if (!ended) kill(pid, SIGKILL), waitpid(pid, &how, 0);
    }
    posix_spawn_file_actions_destroy(&files);
    struct stat st;
    return how == 0 && stat(out, &st) == 0 && st.st_size > 0;
}

static bool lists(const char *kinds, const char *kind) {
    size_t len = strlen(kind);
    for (const char *k = kinds; k && (k = strstr(k, kind)); k += len) if ((k == kinds || k[-1] == ';') && (!k[len] || k[len] == ';')) return true;
    return false;
}

// Has the desktop's own program for such files make one, to unlink and free.
static char *made_thumb(const char *path, const char *uri, const char *kind, uint32_t px) {
    char *out = NULL;
    for (const char *const *dir = bloodcast_data_dirs(); *dir && !out; dir++) {
        char *folder = bloodcast_format("%s/thumbnailers", *dir);
        DIR *all = opendir(folder);
        for (struct dirent *e; all && !out && (e = readdir(all));) {
            if (!ends_with(e->d_name, ".thumbnailer")) continue;
            char *file = bloodcast_format("%s/%s", folder, e->d_name), *text = bloodcast_read_file(file, NULL);
            char *kinds = text ? bloodcast_entry(text, "Thumbnailer Entry", "MimeType", false) : NULL, *exec = lists(kinds, kind) ? bloodcast_entry(text, "Thumbnailer Entry", "Exec", false) : NULL;
            char name[] = "/tmp/bloodcast-XXXXXX.png";
            int fd = exec ? mkostemps(name, 4, O_CLOEXEC) : -1;
            if (fd >= 0) {
                close(fd);
                if (run_thumbnailer(exec, path, uri, name, px)) out = strdup(name);
                else unlink(name);
            }
            free(file), free(text), free(kinds), free(exec);
        }
        if (all) closedir(all);
        free(folder);
    }
    return out;
}

static bool draw_any(const PictureBox *box, const char *path, uint8_t *out, int *w, int *h) {
    if (box->kind == PICTURE_ICON) {
        if ((ends_with(path, ".svg") || ends_with(path, ".svgz")) && draw_svg(box, path, out, w, h)) return true;
        return draw_picture(box, path, out, w, h);
    }
    const char *kind = bloodcast_kind_of(path);
    if (!strncmp(kind, "image/svg", 9) && draw_svg(box, path, out, w, h)) return true;
    if (!strncmp(kind, "image/", 6) && draw_picture(box, path, out, w, h)) return true;
    char *uri = bloodcast_uri_of(path), *known = known_thumb(path, uri), *made = known ? NULL : made_thumb(path, uri, kind, box->w > box->h ? box->w : box->h);
    bool ok = (known || made) && draw_picture(box, known ?: made, out, w, h);
    if (made) unlink(made);
    free(uri), free(known), free(made);
    return ok;
}

bool bloodcast_pictures_served(void) {
    if (!is_helper()) return false;
    prctl(PR_SET_PDEATHSIG, SIGKILL);
    // A picture that claims to be endless must not fill the memory.
    setrlimit(RLIMIT_AS, &(struct rlimit){ 4ull << 30, 4ull << 30 });
    for (;;) {
        struct pollfd more = { 0, POLLIN, 0 };
        if (poll(&more, 1, 8000) <= 0) break;
        Ask ask;
        char path[4096], in_memory[32];
        if (!take_all(0, &ask, sizeof ask) || ask.path >= sizeof path || !take_all(0, path, ask.path)) break;
        path[ask.path] = 0;
        int fd = -1;
        if (ask.bytes) {
            fd = memfd_create("picture", MFD_CLOEXEC);
            uint8_t *bytes = malloc(ask.bytes);
            if (!bytes || !take_all(0, bytes, ask.bytes) || write(fd, bytes, ask.bytes) != (ssize_t)ask.bytes) break;
            free(bytes);
            snprintf(in_memory, sizeof in_memory, "/proc/self/fd/%d", fd);
        }
        size_t need = (size_t)ask.box.w * ask.box.h * 4;
        uint8_t *out = calloc(1, need);
        int w = 0, h = 0;
        uint8_t ok = out && (ask.bytes ? draw_picture(&ask.box, in_memory, out, &w, &h) : draw_any(&ask.box, path, out, &w, &h));
        if (ok) round_corners(&ask.box, w, h, out);
        if (fd >= 0) close(fd);
        bool told = send_all(0, &ok, 1) && (!ok || send_all(0, out, need));
        free(out);
        if (!told) break;
    }
    return true;
}
