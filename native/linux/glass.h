// How each kind of glass looks.
#pragma once
#include <stdbool.h>

// `GlassRim.glow_spread` names one of these; `glass.blood` has the same list.
typedef enum {
    GLASS_REGULAR, // panels, menus and buttons: soft, and evens out what is behind it so that words on it can be read
    GLASS_CLEAR,   // shows what is behind it nearly as it is
    GLASS_LENS,    // the knob of a switch or slider under the finger
    GLASS_RIM,     // only the light all along the edge of a pane, and its shadow
    GLASS_KINDS,
} GlassKind;

// Goes to the shader as it is. Lengths in points, colours and amounts as seen (sRGB), shares of the glass's height.
typedef struct {
    float black, white, chroma, fill;     // where black and white come out, how strong hues do, white laid over all
    float ceiling, ceiling_large, soft, haze; // how much of white is left at the top, on small glass and large; the
                                          // blur, and how much of it small glass takes: large glass takes all
    float bevel, bend, spill, line;       // how wide the edge that bends is, how far it bends at most, how much of
                                          // what lies outside shows on the very edge, and the lit line
    float glow, side, cast_blur, cast;    // light inside the edge, the dark line at the sides, the shadow
    float face[4];                        // all there is when nothing can be seen through it, and how solid it is
} Optics;

Optics bloodcast_optics(GlassKind kind, bool light, bool more_contrast);
