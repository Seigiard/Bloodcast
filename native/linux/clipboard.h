// The clipboard, on X11 and on Wayland (clipboard.c).
#pragma once
#include "host.h"

// A copied picture that is kept in memory: its bytes as the app gave them, or NULL.
const uint8_t *bloodcast_picture(uint64_t id, size_t *len);
// What a new Bloodcast gets from the one it replaces: the pictures, and what lies on the clipboard when that is ours.
void bloodcast_clipboard_pack(Text *out);
void bloodcast_clipboard_unpack(const uint8_t *bytes, size_t len);
// Whether apps in a sandbox can be handed files, and the key with which one app gets those at `paths`, one on a line. To
// free, or NULL. It is good for one time (transfer.c).
bool bloodcast_can_transfer(void);
char *bloodcast_transfer(const char *paths);
// Leaves what is ours to the desktop's clipboard manager, before we end.
void bloodcast_clipboard_leave(void);
