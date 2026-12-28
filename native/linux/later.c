// What Linux has no answer for yet, or never will.
#include "host.h"
// Icons are kept on disk here, so nothing has to be handed over.
void bloodcast_keep_icon(uint64_t kind, float box, float pt, float scale, uint32_t ink, const uint8_t *name, size_t name_len) { (void)kind; (void)box; (void)pt; (void)scale; (void)ink; (void)name; (void)name_len; }
void bloodcast_leave(void) {}
void bloodcast_has_keys(void) {}
void bloodcast_settings_aside(void) {}
void bloodcast_settings_back(void) {}
void bloodcast_right_press(float x, float y, uint64_t control) { (void)x; (void)y; (void)control; }
uint64_t bloodcast_menu_press(uint64_t row) { (void)row; return 0; }
uint64_t bloodcast_menu_state(void) { return 0; }
void bloodcast_form_open(const uint8_t *text, size_t text_len) { (void)text; (void)text_len; }
void bloodcast_form_show(const uint8_t *text, size_t text_len) { (void)text; (void)text_len; }
void bloodcast_form_close(void) {}
void bloodcast_form_choose_app(void) {}
uint64_t bloodcast_form_press(const uint8_t *name, size_t name_len) { (void)name; (void)name_len; return 0; }
void bloodcast_form_key(uint64_t ch, uint64_t code, uint64_t mods) { (void)ch; (void)code; (void)mods; }
uint64_t bloodcast_form_state(void) { return 0; }
void bloodcast_look(const uint8_t *path, size_t path_len) { (void)path; (void)path_len; }
uint64_t bloodcast_looking(void) { return 0; }
uint64_t bloodcast_lock_screen(void) { return 0; }
void bloodcast_step_aside(void) {}
uint64_t bloodcast_menus_read(void) { return 0; }
uint64_t bloodcast_menus_found(uint8_t *out, size_t out_len) { (void)out; (void)out_len; return 0; }
void bloodcast_menus_drop(void) {}
uint64_t bloodcast_menus_choose(uint64_t id, const uint8_t *sorry, size_t sorry_len) { (void)id; (void)sorry; (void)sorry_len; return 0; }
uint64_t bloodcast_photograph(uint64_t settings, const uint8_t *path, size_t path_len) { (void)settings; (void)path; (void)path_len; return 0; }
