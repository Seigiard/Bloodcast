// Files: finding them (files.c), what they are (facts.c), the days they are from (dates.c), and the
// text in screenshots (texts.c).
#pragma once
#include "host.h"
#include <time.h>

// One letter for a kind of file: d folder, i image, v video, a audio, t document, z archive, o anything else.
char bloodcast_letter_of(const char *kind);
// The time of day and the day of `when`, as the user's language writes them, with "Today" and "Yesterday". Free both.
void bloodcast_time_words(time_t when, char **time, char **day);
// Both in one, the day in few letters, to free.
char *bloodcast_time_and_day(time_t when);
// When the user last opened the file at `path`, as other apps noted it, or 0. The first call reads their lists.
time_t bloodcast_last_opened(const char *path);
// Calls `each` with everything on those lists, the newest first or not.
void bloodcast_each_recent(void (*each)(void *, const char *path, time_t when), void *data);

// The text in the screenshot at `path`, to free, or NULL as long as nobody has read it.
char *bloodcast_text_in(const char *path, time_t changed);
// Has those of `paths` that were not read yet read, one after the other. NULL ends the list; takes it over.
void bloodcast_read_texts(char **paths);
