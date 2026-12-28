#include "access.h"

#define HOST(name) __wrap_blood_ui_##name

struct A11yNode {
    uint64_t id, parent;
    Place box;
    uint32_t label_at, label_len, value_at, value_len;
    uint32_t row, of;
    uint8_t role, flags;
    uint16_t reserved;
    uint32_t pad;
};
_Static_assert(sizeof(A11yNode) == 64, "A11yNode");

static size_t find(const Thing *things, size_t count, uint64_t id) {
    size_t i = 0;
    while (i < count && things[i].id != id) i++;
    return i;
}

Thing *bloodcast_thing(const Window *w, uint64_t id) {
    size_t i = id ? find(w->things, w->thing_count, id) : w->thing_count;
    return i < w->thing_count ? &w->things[i] : NULL;
}

Place bloodcast_thing_box(const Window *w, const Thing *t) {
    Place box = t->box;
    int deep = 0;
    for (const Thing *in = t; deep < 128 && (in = bloodcast_thing(w, in->in)); deep++) box.x += in->box.x, box.y += in->box.y;
    return box;
}

// Many are only there for the layout, and a button says itself what is written on it.
static void sort_out(Window *w) {
    for (size_t i = 0; i < w->thing_count; i++) {
        Thing *t = &w->things[i];
        size_t in = i;
        while (in && w->things[in - 1].id != t->in) in--;
        t->up = !in ? 0 : w->things[in - 1].plain ? w->things[in - 1].up : in;
        uint32_t of = t->up ? w->things[t->up - 1].role : THING_GROUP;
        bool holds = t->role == THING_GROUP || t->role == THING_GRID || t->role == THING_SCROLL || t->role == THING_EMBED || t->role == THING_TEXT;
        t->plain = (holds && !*t->label && !*t->value) || (t->role == THING_TEXT && (of == THING_BUTTON || of == THING_SWITCH));
    }
}

static void look_under(Window *w) {
    bool text = false;
    for (size_t i = 0; w->over && i < w->thing_count && !text; i++) {
        const Thing *t = &w->things[i];
        if (t->role != THING_FIELD || t->flags & THING_DISABLED) continue;
        Place box = bloodcast_thing_box(w, t);
        text = w->over_x >= box.x && w->over_y >= box.y && w->over_x < box.x + box.w && w->over_y < box.y + box.h;
    }
    if (text == w->over_text) return;
    w->over_text = text;
    if (w->with) w->with->point(w, text);
}

void bloodcast_over(Window *w, bool on, float x, float y) {
    w->over = on;
    w->over_x = x;
    w->over_y = y;
    look_under(w);
}

static void drop(Thing *things, size_t count) {
    for (size_t i = 0; i < count; i++) free(things[i].label), free(things[i].value);
    free(things);
}

void bloodcast_access_free(Window *w) {
    drop(w->things, w->thing_count);
    w->things = NULL;
    w->thing_count = 0;
}

static char *words(const uint8_t *text, uint64_t len, uint32_t at, uint32_t n) { return (uint64_t)at + n <= len ? bloodcast_text_of(text + at, n) : strdup(""); }

// `nodes` are the new and the changed ones. A new one stands before the next of the old ones, or last. If the old ones
// have another order now, all are there.
uint64_t HOST(a11y_update)(uint64_t handle, const A11yNode *nodes, uint64_t count, const uint64_t *removed, uint64_t removed_count, const uint8_t *text, uint64_t len, uint64_t focus, uint64_t focus_changed) {
    Window **at = bloodcast_windows(), *w;
    while (*at && (*at)->handle != handle) at++;
    if (!(w = *at)) return 0;
    Thing *old = w->things, *all = calloc(w->thing_count + count + 1, sizeof *all);
    size_t old_count = w->thing_count, n = 0, from = 0, next = 0;
    bool *gone = calloc(old_count + 1, 1), ordered = true;
    if (!all || !gone) abort();
    for (uint64_t i = 0; i < removed_count; i++) gone[find(old, old_count, removed[i])] = true;
    for (uint64_t i = 0; i < count; i++) {
        size_t k = find(old, old_count, nodes[i].id);
        if (k == old_count) continue;
        ordered &= k >= next;
        next = k + 1;
        gone[k] = true;
    }
    if (!ordered) memset(gone, true, old_count);
    uint64_t known = 0; // up to which of `nodes` they are new, and the next is the old one `next`
    for (uint64_t i = 0; i <= count; i++) {
        if (!i || i > known) for (known = i, next = old_count; known < count && (next = find(old, old_count, nodes[known].id)) == old_count;) known++;
        for (; from < next; from++) {
            if (gone[from]) continue;
            all[n] = old[from];
            all[n].label = strdup(old[from].label);
            all[n++].value = strdup(old[from].value);
        }
        if (i == count) break;
        const A11yNode *a = &nodes[i];
        all[n++] = (Thing){
            .id = a->id, .in = a->parent, .box = a->box, .role = a->role, .flags = a->flags, .row = a->row, .of = a->of,
            .label = words(text, len, a->label_at, a->label_len), .value = words(text, len, a->value_at, a->value_len),
        };
    }
    free(gone);
    w->things = all;
    w->thing_count = n;
    sort_out(w);
    uint64_t chosen = w->chosen;
    if (focus_changed) w->chosen = focus;
    if (!bloodcast_thing(w, w->chosen)) w->chosen = 0;
    if (bloodcast_read_aloud()) bloodcast_reader_changed(w, old, old_count, chosen);
    drop(old, old_count);
    look_under(w);
    return 1;
}
