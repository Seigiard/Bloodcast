// Windows of other programs on Linux. What can be done with them is up to the desktop: this file finds out which one
// runs, and does what is the same on all.
#include "windows.h"
#include "window.h"
#include "desktop.h"
#include <signal.h>

static size_t look_at_none(struct window *w, size_t most, struct box *rooms, size_t *n) { (void)w; (void)most; (void)rooms; *n = 0; return 0; }
static bool move_none(uint64_t id, struct box *to) { (void)id; (void)to; return false; }
static bool act_on_none(uint64_t id, enum act what) { (void)id; (void)what; return false; }
static const struct desktop k_none = {0, look_at_none, move_none, act_on_none};

static const struct desktop *desktop(void) {
    static const struct desktop *found;
    if (found) return found;
    if (bloodcast_is_hyprland()) found = &bloodcast_on_hyprland;
    else if (bloodcast_is_sway()) found = &bloodcast_on_sway;
    else if (bloodcast_is_kwin()) found = &bloodcast_on_kwin;
    else if (bloodcast_tops_told()) found = bloodcast_has_buttons() ? &bloodcast_on_wlr : &bloodcast_on_wlr_tiled;
    // GNOME on Wayland lets nobody else touch its windows. XWayland would only show some of them.
    else found = getenv("WAYLAND_DISPLAY") || !bloodcast_x() ? &k_none : &bloodcast_on_x11;
    return found;
}

// Nothing listens to other windows while none of ours is open.
static uint64_t done(uint64_t result) {
    if (!bloodcast_windows()[0]) bloodcast_tops_close();
    return result;
}

uint64_t bloodcast_window_powers(void) { return done(desktop()->powers) | (bloodcast_can_pick() ? 64 : 0); }

// The last look at the windows, the one to act on, and the list for the view.
static struct window *g_seen;
static size_t g_count;
static uint64_t g_front;
static char *g_listed;

static size_t look_on(const struct desktop *on, struct box *rooms, size_t *room_count) {
    if (!g_seen) g_seen = calloc(MAX_WINDOWS, sizeof *g_seen);
    *room_count = MAX_ROOMS;
    g_count = g_seen ? on->look(g_seen, MAX_WINDOWS, rooms, room_count) : 0;
    const struct window *front = NULL;
    for (size_t i = 0; i < g_count && !front; i++) if (!g_seen[i].small && !g_seen[i].away) front = &g_seen[i];
    g_front = front ? front->id : 0;
    return front ? (size_t)(front - g_seen) : g_count;
}

static size_t look(struct box *rooms, size_t *room_count) { return look_on(desktop(), rooms, room_count); }

static void forget(void) {
    free(g_seen);
    g_seen = NULL;
    g_count = 0;
}

static uint64_t put(const char *text, size_t n, uint8_t *out, size_t cap) {
    if (n > cap) return 0;
    memcpy(out, text, n);
    return n;
}

// Writes the window in front, then the usable part of each display. The first line is empty when there is no window.
uint64_t bloodcast_window_front(uint8_t *out, size_t cap) {
    struct box rooms[MAX_ROOMS];
    size_t n = 0, at = look(rooms, &n);
    char text[2048];
    int len = 0;
    if (at < g_count) {
        const struct window *w = &g_seen[at];
        len = snprintf(text, sizeof text, "%llu\t%lld\t%lld\t%lld\t%lld\t%d\t%d", (unsigned long long)w->id, (long long)w->at.x, (long long)w->at.y, (long long)w->at.w, (long long)w->at.h, w->fixed, w->full);
    }
    for (size_t i = 0; i < n && len < (int)sizeof text - 100; i++) {
        len += snprintf(text + len, sizeof text - (size_t)len, "\n%lld\t%lld\t%lld\t%lld", (long long)rooms[i].x, (long long)rooms[i].y, (long long)rooms[i].w, (long long)rooms[i].h);
    }
    forget();
    return put(text, (size_t)len, out, cap);
}

uint64_t bloodcast_window_move(uint64_t id, int64_t x, int64_t y, int64_t w, int64_t h, uint8_t *out, size_t cap) {
    struct box to = {x, y, w, h};
    if (!id || id != g_front || !desktop()->move(id, &to)) return 0;
    char text[100];
    int n = snprintf(text, sizeof text, "%lld\t%lld\t%lld\t%lld", (long long)to.x, (long long)to.y, (long long)to.w, (long long)to.h);
    return put(text, (size_t)n, out, cap);
}

// Minimizes the window in front (0), takes it into or out of full screen (1), gives it back to a desktop that arranges
// windows itself (2), or maximizes it the desktop's own way (3). Returns 0 when that can't be done.
uint64_t bloodcast_window_state(uint64_t id, uint64_t what) {
    static const enum act acts[] = {ACT_MINIMIZE, ACT_FULL, ACT_BACK, ACT_MAXIMIZE};
    return done(id && id == g_front && what < 4 && desktop()->act(id, acts[what]));
}

static int place_of(const struct window *w) { return w->small ? 3 : w->away ? 2 : w->id == g_front ? 1 : 0; }

// Lists the windows. Desktops answer within milliseconds, so this is done at once.
void bloodcast_windows_ask(void) {
    struct box rooms[MAX_ROOMS];
    size_t n = 0;
    look(rooms, &n);
    size_t cap = g_count * (sizeof(struct window) + 32 + 4096) + 2, len = 0;
    free(g_listed);
    g_listed = malloc(cap);
    if (!g_listed) return;
    g_listed[len++] = '\n';
    // The one the user came from goes after the others on screen, then those elsewhere, then the minimized ones.
    for (int place = 0; place < 4; place++) for (size_t i = 0; i < g_count; i++) {
        struct window *w = &g_seen[i];
        if (place_of(w) != place) continue;
        for (char *c = w->title; *c; c++) if ((unsigned char)*c < 32) *c = ' ';
        for (char *c = w->app; *c; c++) if ((unsigned char)*c < 32) *c = ' ';
        // Without a desktop file, the shared code looks for the app by what the window calls itself.
        len += (size_t)snprintf(g_listed + len, cap - len, "%llu\t%d\t%s\t%s\t%s\n", (unsigned long long)w->id, w->small, bloodcast_app_of(w->app) ?: w->app, w->app, w->title);
    }
    g_listed[len] = 0;
    forget();
    bloodcast_wake_loop();
}

uint64_t bloodcast_windows_found(uint8_t *out, size_t cap) {
    if (!g_listed) return 0;
    size_t need = strlen(g_listed);
    if (cap < need) return need;
    memcpy(out, g_listed, need);
    free(g_listed);
    g_listed = NULL;
    return need;
}

void bloodcast_windows_forget(void) {
    free(g_listed);
    g_listed = NULL;
}

// --- Apps

#define MOST_IDS 16

typedef struct { int ids[MOST_IDS]; size_t count; } Ids;

// GNOME on Wayland lets others see and close at least the windows of XWayland.
static const struct desktop *reachable(void) { return desktop() == &k_none && bloodcast_x() ? &bloodcast_on_x11 : desktop(); }

#define COUNT -1

// Whether a window belongs to the app at `path`, or to the process `pid` without one.
static bool is_of(const struct window *w, const char *path, int64_t pid) {
    const char *is = path ? bloodcast_app_of(w->app) : NULL;
    return path ? is && !strcmp(is, path) : w->pid == pid;
}

// Does `what` with each window of the app at `path`, or of the process `pid` without one. Returns with how many that
// worked, and adds the processes they belong to to `ids`.
static uint64_t each_window(const char *path, int64_t pid, int what, Ids *ids) {
    const struct desktop *on = reachable();
    struct box rooms[MAX_ROOMS];
    size_t n = 0;
    uint64_t count = 0;
    look_on(on, rooms, &n);
    for (size_t i = 0; i < g_count; i++) {
        const struct window *w = &g_seen[i];
        if (!is_of(w, path, pid)) continue;
        if (what == ACT_MINIMIZE && w->small) continue;
        if (ids && w->pid > 1 && ids->count < MOST_IDS) ids->ids[ids->count++] = w->pid;
        count += what == COUNT || on->act(w->id, (enum act)what);
    }
    forget();
    return count;
}

// Takes the windows of the running app at `path` off the screen. Returns how many were on it.
uint64_t bloodcast_hide_app(const uint8_t *bytes, size_t len) {
    char *path = bloodcast_text_of(bytes, len);
    uint64_t count = each_window(path, 0, ACT_MINIMIZE, NULL);
    free(path);
    return done(count);
}

typedef struct { char *path; int64_t pid; } Closed;

// Who still has a window a moment after it was told to close asks something. That has to be seen.
static void bring_question(void *data) {
    Closed *c = data;
    const struct desktop *on = reachable();
    struct box rooms[MAX_ROOMS];
    size_t n = 0;
    look_on(on, rooms, &n);
    // The first is the one used last, but the question itself goes before its window.
    const struct window *best = NULL;
    for (size_t i = 0; i < g_count; i++) {
        const struct window *w = &g_seen[i];
        if (is_of(w, c->path, c->pid) && (!best || (best->small && !w->small) || (!best->child && w->child))) best = w;
    }
    if (best) on->act(best->id, ACT_RAISE);
    forget();
    free(c->path);
    free(c);
    done(0);
}

// Tells the windows of an app or a process to close, which can still ask what to do with unsaved work. Returns how many
// it has.
static uint64_t close_windows(const char *path, int64_t pid) {
    uint64_t count = each_window(path, pid, ACT_CLOSE, NULL);
    if (!count) return 0;
    Closed *c = malloc(sizeof *c);
    *c = (Closed){ path ? strdup(path) : NULL, pid };
    bloodcast_after(600, bring_question, c);
    return count;
}

bool bloodcast_close_windows_of(int64_t pid) { return done(close_windows(NULL, pid)) > 0; }

// Nobody can ask it to quit. It can only be ended, which loses what is not saved. `MUST_END` in native.blood.
#define MUST_END (1ull << 32)

static uint64_t end_all(const Ids *ids) {
    uint64_t count = 0;
    for (size_t i = 0; i < ids->count; i++) count += kill(ids->ids[i], SIGTERM) == 0;
    return count;
}

static void add_processes(const char *path, Ids *ids) {
    if (!bloodcast_wl()) return;
    ids->count += bloodcast_processes_of(path, ids->ids + ids->count, MOST_IDS - ids->count);
    int pid = desktop() == &k_none ? bloodcast_bus_process(path) : 0;
    for (size_t i = 0; i < ids->count; i++) if (ids->ids[i] == pid) return;
    if (pid > 1 && ids->count < MOST_IDS) ids->ids[ids->count++] = pid;
}

static uint64_t quit(const char *path) {
    uint64_t count = close_windows(path, 0);
    if (count) return count;
    Ids ids = {};
    add_processes(path, &ids);
    if (!ids.count) return 0;
    // An app without a window has nothing that is not saved.
    if (desktop() != &k_none) return end_all(&ids);
    return bloodcast_gnome_quit(path, ids.ids, ids.count) ? 1 : MUST_END;
}

// Asks the running app at `path` to quit; it can still ask what to do with unsaved work. Returns how many windows or
// processes were asked, or `MUST_END`.
uint64_t bloodcast_quit_app(const uint8_t *bytes, size_t len) {
    char *path = bloodcast_text_of(bytes, len);
    uint64_t count = quit(path);
    free(path);
    return done(count);
}

// An app that is to be opened again once it is over.
typedef struct {
    char *path;
    Ids ids;
    bool unseen; // it has no window that we know of, only processes
    uint64_t until, over; // when we give up, and since when it has no window
} Again;

static int again;

bool bloodcast_restarts(void) { return again > 0; }

static void open_once_over(void *data) {
    Again *a = data;
    uint64_t now = bloodcast_now_ns();
    bool lives = false;
    for (size_t i = 0; i < a->ids.count; i++) lives |= kill(a->ids.ids[i], 0) == 0;
    bool open = a->unseen ? lives : each_window(a->path, 0, COUNT, NULL) > 0;
    if (!open && !a->over) a->over = now;
    // Opened while it is still ending, many an app only finds itself. One that lives on without windows shows them again.
    if (open ? now < a->until : lives && now - a->over < 3000000000u) {
        bloodcast_after(a->until - now > 57000000000u ? 250 : 1000, open_once_over, a);
        return;
    }
    again--;
    if (!open) bloodcast_launch(a->path, NULL, NULL);
    free(a->path);
    free(a);
    done(0);
}

// Quits or ends the running app at `path` and opens it again. When it asks about unsaved work and gets no answer for a
// minute, it just stays. Returns the same as `bloodcast_quit_app`.
static uint64_t start_again(const uint8_t *bytes, size_t len, bool end) {
    Again *a = calloc(1, sizeof *a);
    a->path = bloodcast_text_of(bytes, len);
    a->unseen = !each_window(a->path, 0, COUNT, &a->ids);
    add_processes(a->path, &a->ids);
    uint64_t count = end ? end_all(&a->ids) : quit(a->path);
    if (count && count != MUST_END) {
        again++;
        a->until = bloodcast_now_ns() + 60000000000u;
        bloodcast_after(250, open_once_over, a);
    } else {
        free(a->path);
        free(a);
    }
    return done(count);
}

uint64_t bloodcast_restart_app(const uint8_t *bytes, size_t len) { return start_again(bytes, len, false); }

// Ends the app at `path`, which `MUST_END` was said of, and opens it again with `anew`. Returns how many processes it had.
uint64_t bloodcast_end_app(uint64_t anew, const uint8_t *bytes, size_t len) {
    if (anew) return start_again(bytes, len, true);
    char *path = bloodcast_text_of(bytes, len);
    Ids ids = {};
    add_processes(path, &ids);
    free(path);
    return end_all(&ids);
}

// --- One window

uint64_t bloodcast_window_raise(uint64_t id) { return done(desktop()->act(id, ACT_RAISE)); }

// Hides the other windows (0), shows the hidden ones (1), or closes those of the other apps (2) or of all (3), which can
// still ask what to do with unsaved work. "Other" leaves out the app in front. Returns how many there were. Shows the
// desktop, or the windows again, with 4.
uint64_t bloodcast_all_apps(uint64_t what) {
    if (what == 4) return done(desktop()->act(0, ACT_DESKTOP));
    struct box rooms[MAX_ROOMS];
    size_t n = 0, front = look(rooms, &n);
    uint64_t count = 0;
    const char *app = front < g_count && what != 3 ? g_seen[front].app : NULL;
    for (size_t i = 0; i < g_count; i++) {
        const struct window *w = &g_seen[i];
        if (what != 1 && (i == front ? what != 3 : app && *app && !strcmp(app, w->app))) continue;
        if (what < 2 && w->small != (what == 1)) continue;
        count += desktop()->act(w->id, what == 0 ? ACT_MINIMIZE : what == 1 ? ACT_SHOW : ACT_CLOSE);
    }
    // The one in front stays there.
    if (what == 1 && count && g_front) desktop()->act(g_front, ACT_RAISE);
    forget();
    return done(count);
}
