#include "glass.h"

// Black, white, the ceilings, the bevel and the bend follow what the system's own glass filter is set to, the lines and
// the glow what they measure on a Mac.
static const Optics GLASS[2][GLASS_KINDS] = {
    { // dark
        [GLASS_REGULAR] = {0.125f, 1.125f, 1.30f, 0.0f, 0.60f, 0.35f, 8.0f, 0.5f, 0.25f, 0.50f, 0.60f, 0.13f, 0.085f, 0.72f, 14.0f, 0.13f, {0.185f, 0.178f, 0.183f, 1.0f}},
        [GLASS_CLEAR] = {0.126f, 1.083f, 1.06f, 0.0f, 0.92f, 0.92f, 0.75f, 1.0f, 0.36f, 0.65f, 0.0f, 0.18f, 0.06f, 0.70f, 14.0f, 0.0f, {0.240f, 0.235f, 0.240f, 1.0f}},
        [GLASS_LENS] = {0.02f, 1.0f, 1.05f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.36f, 0.65f, 0.0f, 0.55f, 0.10f, 0.45f, 9.0f, 0.22f, {0.880f, 0.880f, 0.880f, 1.0f}},
        [GLASS_RIM] = {.bevel = 0.25f, .spill = -1.0f, .line = 0.13f, .glow = 0.085f, .cast_blur = 14.0f, .cast = 0.13f},
    },
    { // light
        [GLASS_REGULAR] = {0.40f, 1.03f, 1.20f, 0.20f, 0.857f, 0.857f, 8.0f, 0.5f, 0.25f, 0.50f, 0.60f, 0.90f, 0.20f, 0.16f, 16.0f, 0.10f, {0.975f, 0.975f, 0.980f, 1.0f}},
        [GLASS_CLEAR] = {0.126f, 1.083f, 1.06f, 0.0f, 0.92f, 0.92f, 0.75f, 1.0f, 0.36f, 0.65f, 0.0f, 0.70f, 0.12f, 0.22f, 14.0f, 0.06f, {0.930f, 0.930f, 0.935f, 1.0f}},
        [GLASS_LENS] = {0.0f, 1.0f, 1.05f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.36f, 0.65f, 0.0f, 0.90f, 0.15f, 0.18f, 9.0f, 0.12f, {1.0f, 1.0f, 1.0f, 1.0f}},
        [GLASS_RIM] = {.bevel = 0.25f, .spill = -1.0f, .line = 0.85f, .glow = 0.20f, .cast_blur = 16.0f, .cast = 0.10f},
    },
};

Optics bloodcast_optics(GlassKind kind, bool light, bool more_contrast) {
    Optics o = GLASS[light][kind];
    if (more_contrast) {
        // Nothing shows through, and a line goes all around, dark on light: `spill` and `line` below 0 ask for that.
        o.spill = -1.0f;
        o.glow = o.side = 0.0f;
        o.line = light ? -0.55f : 0.6f;
    }
    return o;
}
