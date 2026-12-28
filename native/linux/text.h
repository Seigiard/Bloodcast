// Fonts and shaping, for drawing and measuring alike. FreeType, HarfBuzz and Fontconfig are opened by the first text.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// One shaped glyph: `font` is a sized font, for `bloodcast_text_raster`. Lengths are in pixels.
typedef struct {
    uint32_t gid, cluster;
    float    adv, dx, dy;
    uint16_t font;
} Shaped;

typedef struct {
    float ascent, descent, line, cap;
} FontMetrics;

typedef struct {
    uint32_t w, h;
    int32_t  left, top; // from the pen, upwards
    bool     color;  // sRGB with alpha, premultiplied, instead of coverage
    uint8_t *pixels; // rows of w (or w * 4) bytes, good until the next call
} Raster;

// `size_16` is a size in sixteenths of a point, as in TextRun.
bool          bloodcast_text_font(uint32_t face, uint32_t size_16, float scale, FontMetrics *out);
// Good until the next call.
const Shaped *bloodcast_text_shape(uint32_t face, uint32_t size_16, float scale, const uint8_t *s, uint32_t len, uint32_t *count, float *width);
bool          bloodcast_text_ellipsis(uint32_t face, uint32_t size_16, float scale, Shaped *out);
bool          bloodcast_text_raster(uint16_t font, uint32_t gid, uint32_t quarter, bool heavy, Raster *out);
// Which size and file a sized font stands for: what a glyph's picture is kept under.
uint64_t      bloodcast_text_key(uint16_t font);
// Whether its glyphs stand on whole pixels, as nobody sees a quarter of one there.
bool          bloodcast_text_large(uint16_t font);
