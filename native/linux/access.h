// What is in a window, for those who read it with a screen reader. Blood tells after each frame what has changed.
#pragma once
#include "window.h"

enum { THING_GROUP, THING_GRID, THING_SCROLL, THING_LIST, THING_ROW, THING_HEADING, THING_TEXT, THING_BUTTON, THING_FIELD, THING_SWITCH, THING_DIALOG, THING_EMBED };
enum { THING_CHECKED = 1, THING_EXPANDED = 2, THING_SELECTED = 4, THING_DISABLED = 8, THING_SELECTABLE = 16, THING_READ_ONLY = 32 };
enum { THING_PRESS = 1, THING_TAKE_KEYS };

typedef struct { float x, y, w, h; } Place;

// They come in the order they are read in, each after the one it is in.
typedef struct Thing {
    uint64_t id, in; // 0 is the window
    Place box;       // from the top left of the one it is in
    uint32_t role, flags;
    uint32_t row, of; // in a list, from 1
    char *label, *value;
    // Whether it only puts others in their places, and which of those that don't it is in, from 1, or 0 for the window.
    bool plain;
    size_t up;
} Thing;

Thing *bloodcast_thing(const Window *w, uint64_t id);
// Where it is in the window, in points.
Place bloodcast_thing_box(const Window *w, const Thing *t);

// --- The screen reader (reader.c)

// Whether one is there and wants to know what changes.
bool bloodcast_read_aloud(void);
// Things of `w` have changed. `before` and `chosen` are what there was.
void bloodcast_reader_changed(Window *w, const Thing *before, size_t count, uint64_t chosen);
