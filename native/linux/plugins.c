// The plugin host requires macOS. Expose an empty inventory on Linux and reject
// state changes so a saved binding cannot dispatch an unavailable command.
#include <stdint.h>
#include <stddef.h>

uint64_t bloodcast_plugins_load(const uint8_t *home, size_t n, uint8_t *out, size_t cap) { return 0; }
uint64_t bloodcast_plugins_inventory(uint8_t *out, size_t cap) { return 0; }
uint64_t bloodcast_plugins_switch(const uint8_t *key, size_t n, uint64_t enabled) { return 0; }
uint64_t bloodcast_plugins_invoke(const uint8_t *key, size_t n) { return 0; }
uint64_t bloodcast_plugins_query(const uint8_t *text, size_t n, uint8_t *out, size_t cap) { return 0; }
uint64_t bloodcast_plugins_poll(const uint8_t *paths, size_t n, uint8_t *out, size_t cap) { return 0; }
uint64_t bloodcast_plugins_busy(void) { return 0; }
void bloodcast_plugins_stop(void) {}
uint64_t bloodcast_preferences_load(uint8_t *out, size_t cap) { return 0; }
uint64_t bloodcast_preferences_save(const uint8_t *data, size_t n) { return 0; }
void bloodcast_transform_clear(void) {}
void bloodcast_transform_send(void) {}
uint64_t bloodcast_transform_replace(void) { return 0; }
void bloodcast_clear_secret(void) {}
