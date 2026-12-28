// What the user has set in their desktop (settings.c).
#pragma once
#include "host.h"

// Asks for all of it, and listens for changes.
void bloodcast_settings_read(void);
// Whether the desktop has answered, or won't.
bool bloodcast_settings_known(void);
// The value of a key such as "icon-theme", or NULL as long as it is not known. Good until the loop turns.
const char *bloodcast_setting(const char *key);
uint64_t bloodcast_more_contrast(void);
