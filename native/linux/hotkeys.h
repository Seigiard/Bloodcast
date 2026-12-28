// Shortcuts that work in every app (hotkeys.c).
#pragma once
#include <fcntl.h>
#include <stdint.h>
#include <xkbcommon/xkbcommon.h>

// Their modifiers, as Bloodcast counts them.
enum { HOTKEY_SUPER = 1, HOTKEY_SHIFT = 2, HOTKEY_ALT = 4, HOTKEY_CTRL = 8 };

uint32_t bloodcast_sym_of(uint32_t code);
void bloodcast_hotkey_pressed(uint64_t id);
// The user has another keyboard now, or another layout: takes the keys on X11 where they are there.
void bloodcast_x_keys_moved(void);
char *bloodcast_output_of(char *const *argv);
// Gives the desktop back what it gave up for our shortcut.
void bloodcast_give_back(void);
