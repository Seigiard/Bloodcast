// Shortcuts that work in every app (hotkeys.c).
#pragma once
#include <fcntl.h>
#include <stdint.h>
#include <xkbcommon/xkbcommon.h>

// Their modifiers, as Bloodcast counts them.
enum { HOTKEY_SUPER = 1, HOTKEY_SHIFT = 2, HOTKEY_ALT = 4, HOTKEY_CTRL = 8 };

uint32_t bloodcast_sym_of(uint32_t code);
void bloodcast_hotkey_pressed(uint64_t id);
char *bloodcast_output_of(char *const *argv);
