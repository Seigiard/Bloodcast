// The shaders. Each program is this file with VERTEX or FRAGMENT and its own name defined.
//
// Quads, strokes, triangles, images and glyphs are Blood's own (pkg/ui/mac/shaders.metal.inc), so that a frame looks the
// same here as on macOS. Colours are linear and premultiplied. The first row of every picture is its top.
precision highp float;
precision highp int;
precision highp sampler2D;

uniform vec4 u_view;  // the size of the frame in points, pixels per point
uniform sampler2D u_clips;

#define PX (u_view.z)
#define SOFT (0.5 / max(u_view.z, 1.0)) // half of the ramp of a smooth edge

const uint NO_CLIP = 0xFFFFFFFFu;

#ifdef VERTEX

vec2 corner() { return vec2(float((0x1Au >> uint(gl_VertexID)) & 1u), float((0x34u >> uint(gl_VertexID)) & 1u)); }

vec4 place(vec2 pt) { return vec4(pt / max(u_view.xy, vec2(1.0)) * 2.0 - 1.0, 0.0, 1.0); }

void clip_at(uint slot, out vec4 box, out vec4 radii) {
    ivec2 size = textureSize(u_clips, 0);
    ivec2 at = ivec2(int(slot % uint(size.x / 2)) * 2, int(slot / uint(size.x / 2)));
    if (slot == NO_CLIP) { box = vec4(0.0); radii = vec4(0.0); return; }
    if (at.y >= size.y) { box = vec4(0.0, 0.0, -1.0, -1.0); radii = vec4(0.0); return; }
    box = texelFetch(u_clips, at, 0);
    radii = texelFetch(u_clips, at + ivec2(1, 0), 0);
}

void clip_of(uint flags, vec4 own, out vec4 box, out vec4 radii) {
    box = own;
    radii = vec4(0.0);
    if ((flags & 32u) != 0u) clip_at(flags >> 16u, box, radii);
}

#else

out vec4 o_color;

// How much of a point its clip leaves, 0 to 1. No box at all leaves everything.
float clip_coverage(vec4 box, vec4 radii, vec2 pt) {
    if (box == vec4(0.0)) return 1.0;
    vec2 lo = box.xy, hi = box.xy + box.zw;
    if (!(box.z > 0.0 && box.w > 0.0) || any(lessThan(pt, lo)) || any(greaterThan(pt, hi))) return 0.0;
    vec4 r = vec4(greaterThan(radii, vec4(0.01))) * radii;
    if (max(max(r.x, r.y), max(r.z, r.w)) <= 0.01) return 1.0;
    vec2 q = max(lo - pt, pt - hi);
    float d = max(q.x, q.y);
    if (r.x > 0.0 && pt.x < lo.x + r.x && pt.y < lo.y + r.x) d = max(d, length(pt - (lo + r.x)) - r.x);
    if (r.y > 0.0 && pt.x > hi.x - r.y && pt.y < lo.y + r.y) d = max(d, length(pt - vec2(hi.x - r.y, lo.y + r.y)) - r.y);
    if (r.z > 0.0 && pt.x > hi.x - r.z && pt.y > hi.y - r.z) d = max(d, length(pt - (hi - r.z)) - r.z);
    if (r.w > 0.0 && pt.x < lo.x + r.w && pt.y > hi.y - r.w) d = max(d, length(pt - vec2(lo.x + r.w, hi.y - r.w)) - r.w);
    return clamp(0.5 - d / (2.0 * SOFT), 0.0, 1.0);
}

vec3 encode(vec3 c) {
    return mix(1.055 * pow(max(c, vec3(0.0031308)), vec3(1.0 / 2.4)) - 0.055, c * 12.92, vec3(lessThanEqual(c, vec3(0.0031308))));
}

vec3 decode(vec3 c) {
    return mix(pow(max(c + 0.055, vec3(0.09545)) / 1.055, vec3(2.4)), c / 12.92, vec3(lessThanEqual(c, vec3(0.04045))));
}

// Half a step of noise, so that a soft ramp shows no bands in 8 bits.
float noise() { return (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0; }

vec4 dithered(vec4 c) {
    vec3 slope = clamp(2.27488 * pow(max(c.rgb / max(c.a, 1e-6), vec3(0.0031308)), vec3(7.0 / 12.0)), vec3(1.0 / 12.92), vec3(1.0));
    return vec4(max(c.rgb + noise() * slope * c.a, vec3(0.0)), c.a);
}

// Continuous corners, which go over to true arcs where a shape is nearly a pill.
float rounded(vec2 p, vec2 box, float r, bool squircle) {
    float least = min(box.x, box.y), rad = min(r, least);
    vec2 q = abs(p) - (box - rad), qp = max(q, vec2(0.0));
    float outer = length(qp);
    if (squircle && rad > 1.5 && rad < least * 0.95 && qp.x > 0.0 && qp.y > 0.0) {
        float e = mix(2.7, 2.0, smoothstep(0.55, 0.95, rad / max(least, 1e-4)));
        vec2 n = qp / rad;
        outer = pow(pow(n.x, e) + pow(n.y, e), 1.0 / e) * rad;
    }
    return outer + min(max(q.x, q.y), 0.0) - rad;
}

float corner_radius(vec2 p, vec4 r) {
    vec2 pair = p.x > 0.0 ? r.yz : r.xw;
    return max(p.y > 0.0 ? pair.y : pair.x, 0.0);
}

float erf(float x) {
    float a = abs(x), t = 1.0 / (1.0 + 0.3275911 * a);
    return sign(x) * (1.0 - (((((1.061405429 * t - 1.453152027) * t) + 1.421413741) * t - 0.284496736) * t + 0.254829592) * t * exp(-a * a));
}

// A box with round corners after a Gaussian blur.
float soft_box(vec2 p, vec2 box, float r, float sigma, bool sharp) {
    float s = max(sigma * 0.5, 0.5), k = 1.0 / (1.41421356 * s);
    vec2 qa = abs(p);
    if (sharp) {
        float gx = 0.5 * (erf((box.x - qa.x) * k) + erf((box.x + qa.x) * k));
        float gy = 0.5 * (erf((box.y - qa.y) * k) + erf((box.y + qa.y) * k));
        return clamp(gx * gy, 0.0, 1.0);
    }
    float rad = clamp(r, 0.0, min(box.x, box.y));
    vec2 q = qa - (box - rad);
    float d = length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - rad;
    float base = 0.5 * (1.0 - erf(d * k));
    float delta = 3.0 * s * s / (2.0 * max(rad, 1e-3));
    float arc = 0.6666667 * base + 0.3333333 * (0.5 * (1.0 - erf((d + delta) * k)));
    float w = q.x > 0.0 && q.y > 0.0 ? 1.0 : q.y > 0.0 ? clamp(0.5 + q.x * (0.5 / s), 0.0, 1.0) : q.x > 0.0 ? clamp(0.5 + q.y * (0.5 / s), 0.0, 1.0) : 0.0;
    return clamp(mix(base, arc, w), 0.0, 1.0);
}

float cross2(vec2 a, vec2 b) { return a.x * b.y - a.y * b.x; }

#endif

// --- Quads, and the shadows that glass casts

#if defined(QUAD) || defined(GLASS) || defined(GLASS_PLAIN) || defined(GLASS_SHADOW)
#ifdef VERTEX
layout(location = 0) in vec4 a_rect;
layout(location = 1) in vec4 a_clip;
layout(location = 2) in uvec2 a_kind;
layout(location = 3) in vec4 a_radii;
layout(location = 4) in vec4 a_border;
layout(location = 5) in vec4 a_fill;
layout(location = 6) in vec4 a_ink;
layout(location = 7) in vec4 a_shadow;
out vec2 v_pt;
flat out vec4 v_rect, v_clip, v_clip_radii, v_radii, v_border, v_fill, v_ink, v_shadow;
flat out uvec2 v_kind;
#ifdef GLASS_SHADOW
uniform vec4 u_cast; // the blur of the shadow
#endif

void main() {
    float pad = 1.5;
#ifdef QUAD
    if (a_kind.x == 0u && a_shadow.x > 0.01 && a_shadow.w > 0.001) pad = a_shadow.x * 2.4 + abs(a_shadow.y) + 2.0;
#endif
#ifdef GLASS_SHADOW
    pad = u_cast.x * 2.7 + 2.0;
#endif
    v_pt = a_rect.xy - pad + corner() * (a_rect.zw + 2.0 * pad);
    v_rect = a_rect; v_radii = a_radii; v_border = a_border; v_fill = a_fill; v_ink = a_ink; v_shadow = a_shadow; v_kind = a_kind;
    clip_of(a_kind.y, a_clip, v_clip, v_clip_radii);
    gl_Position = place(v_pt);
}
#else
in vec2 v_pt;
flat in vec4 v_rect, v_clip, v_clip_radii, v_radii, v_border, v_fill, v_ink, v_shadow;
flat in uvec2 v_kind;
#endif
#endif

#if defined(QUAD) && defined(FRAGMENT)
float shadow_radius(vec2 p, float sigma) {
    float s = max(sigma * 0.5, 0.5), x = smoothstep(-s, s, p.x);
    return mix(mix(v_radii.x, v_radii.y, x), mix(v_radii.w, v_radii.z, x), smoothstep(-s, s, p.y));
}

void main() {
    float clipped = clip_coverage(v_clip, v_clip_radii, v_pt);
    if (clipped <= 0.0005) discard;
    vec2 box = v_rect.zw * 0.5, p = v_pt - (v_rect.xy + box);
    if (v_kind.x == 4u) { // a glow
        float d2 = dot(p / max(box, vec2(1e-4)), p / max(box, vec2(1e-4)));
        if (d2 >= 1.0) discard;
        float sigma = v_shadow.x > 0.01 ? v_shadow.x : 0.45, k = 0.5 / (sigma * sigma), rest = exp(-k);
        o_color = dithered(v_fill * (clamp((exp(-k * d2) - rest) / max(1.0 - rest, 1e-5), 0.0, 1.0) * (1.0 - d2) * clipped));
        return;
    }
    float most = max(max(v_radii.x, v_radii.y), max(v_radii.z, v_radii.w));
    float d = rounded(p, box, corner_radius(p, v_radii), (v_kind.y & 1u) != 0u);
    // Boxes without round corners cover whole pixels, or two that touch would show a seam.
    float cov = most <= 0.01 ? float(abs(p.x) <= box.x && abs(p.y) <= box.y) : clamp(0.5 - d / (2.0 * SOFT), 0.0, 1.0);
    if (v_kind.x == 5u) { // two colours
        if (cov <= 0.0005) discard;
        vec2 at = clamp((v_pt - v_rect.xy) / max(v_rect.zw, vec2(1.0)), 0.0, 1.0);
        float ring = v_border.x > 0.01 && v_shadow.y > 0.001 ? clamp(v_shadow.y * (cov - clamp(0.5 - (d + v_border.x) / (2.0 * SOFT), 0.0, 1.0)), 0.0, 1.0) : 0.0;
        o_color = dithered((vec4(ring) + mix(v_fill, v_ink, v_shadow.x > 0.5 ? at.y : at.x) * max(cov - ring, 0.0)) * clipped);
        return;
    }
    vec4 shade = vec4(0.0);
    if (v_shadow.x > 0.01 && v_shadow.w > 0.001) {
        vec2 sp = p - vec2(0.0, v_shadow.y);
        shade.a = soft_box(sp, box, shadow_radius(sp, v_shadow.x), v_shadow.x, most <= 0.01) * v_shadow.w;
    }
    vec4 line = v_border.x > 0.01 && v_ink.a > 0.001 ? v_ink * clamp(cov - clamp(0.5 - (d + v_border.x) / (2.0 * SOFT), 0.0, 1.0), 0.0, 1.0) : vec4(0.0);
    vec4 face = line + v_fill * max(cov - line.a, 0.0);
    vec4 c = (face + shade * (1.0 - clamp(face.a, 0.0, 1.0))) * clipped;
    if (c.a <= 0.0005) discard;
    o_color = shade.a > 0.0 && face.a < 1.0 ? dithered(c) : c;
}
#endif

// --- Strokes

#ifdef STROKE
#ifdef VERTEX
layout(location = 0) in vec4 a_ctrl;
layout(location = 1) in vec4 a_end;
layout(location = 2) in vec4 a_arc;
layout(location = 3) in vec4 a_ink;
layout(location = 4) in uvec4 a_info;
out vec2 v_pt;
flat out vec4 v_ctrl, v_end, v_arc, v_ink, v_clip, v_clip_radii;
flat out uvec4 v_info;

void main() {
    float pad = a_end.z + 2.0;
    vec2 lo, hi;
    if (a_info.w == 2u) {
        lo = a_ctrl.xy - (a_end.x + pad);
        hi = a_ctrl.xy + (a_end.x + pad);
    } else {
        lo = min(a_ctrl.xy, min(a_ctrl.zw, a_end.xy)) - pad;
        hi = max(a_ctrl.xy, max(a_ctrl.zw, a_end.xy)) + pad;
    }
    v_pt = mix(lo, hi, corner());
    v_ctrl = a_ctrl; v_end = a_end; v_arc = a_arc; v_ink = a_ink; v_info = a_info;
    clip_at(a_info.x, v_clip, v_clip_radii);
    gl_Position = place(v_pt);
}
#else
in vec2 v_pt;
flat in vec4 v_ctrl, v_end, v_arc, v_ink, v_clip, v_clip_radii;
flat in uvec4 v_info;

vec2 curve(float t) { return mix(mix(v_ctrl.xy, v_ctrl.zw, t), mix(v_ctrl.zw, v_end.xy, t), t); }

float nearest(vec2 p) {
    float t = 0.5;
    for (int i = 0; i < 5; i++) {
        vec2 along = 2.0 * mix(v_ctrl.zw - v_ctrl.xy, v_end.xy - v_ctrl.zw, t);
        t = clamp(t - dot(curve(t) - p, along) / (dot(along, along) + 1e-5), 0.0, 1.0);
    }
    return t;
}

float speed_sum(float x, float d2, float eps) {
    float r = sqrt(x * x + d2);
    return 0.5 * (x * r + (d2 > eps ? d2 * sign(x) * log(max((abs(x) + r) / sqrt(d2), 1.0)) : 0.0));
}

// Half the length of the curve up to t.
float length_to(vec2 a, vec2 b, float t) {
    float c2 = dot(a, a), a2 = dot(b, b);
    if (a2 <= 1e-4 * c2) return t * length(a + (0.5 * t) * b);
    float sa = sqrt(a2), u0 = dot(a, b) / sa, d2 = max(c2 - u0 * u0, 0.0), eps = 1e-10 * max(c2, a2);
    return max((speed_sum(u0 + sa * t, d2, eps) - speed_sum(u0, d2, eps)) / sa, 0.0);
}

float at_length(vec2 a, vec2 b, float total, float part) {
    if (part <= 0.0 || part >= 1.0 || total <= 1e-6) return part;
    float lo = 0.0, hi = 1.0, t = part;
    for (int i = 0; i < 6; i++) {
        float off = length_to(a, b, t) - part * total;
        if (abs(off) <= 1e-5 * total) return t;
        if (off < 0.0) lo = t; else hi = t;
        float speed = length(a + t * b), next = speed > 1e-5 ? t - off / speed : 0.5 * (lo + hi);
        t = next > lo && next < hi ? next : 0.5 * (lo + hi);
    }
    return t;
}

void main() {
    float half_w = v_end.z, len = v_end.w, soft = 0.75 / max(PX, 1.0);
    float clipped = clip_coverage(v_clip, v_clip_radii, v_pt);
    if (clipped <= 0.0005) discard;
    float s0 = v_arc.x, s1 = v_arc.y, feather = v_arc.z, period = v_arc.w;
    bool dashed = (v_info.z & 16u) != 0u && period > 0.01, is_arc = v_info.w == 2u;
    float a0 = v_ctrl.z, sweep = v_ctrl.w - a0, d, t;
    vec2 p = v_pt;
    if (is_arc) {
        vec2 v = p - v_ctrl.xy;
        d = abs(length(v) - v_end.x);
        float turn = dot(v, v) >= 1e-12 ? atan(v.y, v.x) - a0 : 0.0;
        turn = sweep >= 0.0 ? mod(turn, 6.2831853) : -mod(-turn, 6.2831853);
        t = sweep == 0.0 ? 0.0 : turn / sweep;
    } else {
        t = nearest(p);
        d = length(p - curve(t));
    }
    float raw = t, total = 0.0;
    vec2 a = v_ctrl.zw - v_ctrl.xy, b = v_ctrl.xy - 2.0 * v_ctrl.zw + v_end.xy;
    if (!is_arc && (s0 > 0.0 || s1 < 1.0 || feather > 0.01 || dashed) && dot(b, b) > 1e-4 * dot(a, a)) {
        total = length_to(a, b, 1.0);
        if (total > 1e-6 && t > 0.0 && t < 1.0) t = clamp(length_to(a, b, t) / total, 0.0, 1.0);
    }
    if ((v_info.z & 1u) != 0u) { // round ends
        vec2 e0, e1;
        if (is_arc) {
            e0 = v_ctrl.xy + v_end.x * vec2(cos(a0 + sweep * s0), sin(a0 + sweep * s0));
            e1 = v_ctrl.xy + v_end.x * vec2(cos(a0 + sweep * s1), sin(a0 + sweep * s1));
        } else {
            e0 = curve(total > 1e-6 ? at_length(a, b, total, s0) : s0);
            e1 = curve(total > 1e-6 ? at_length(a, b, total, s1) : s1);
        }
        float d0 = length(p - e0), d1 = length(p - e1), end = min(d0, d1);
        if (t < s0 || t > s1) {
            if (end > half_w + soft) discard;
            d = end;
            t = d0 <= d1 ? s0 : s1;
        } else d = min(d, end);
    } else {
        if (t < s0 || t > s1) discard;
        if (!is_arc) {
            vec2 whole = v_end.xy - v_ctrl.xy, first = dot(a, a) < 1e-8 ? whole : a, last = v_end.xy - v_ctrl.zw;
            if (dot(last, last) < 1e-8) last = whole;
            if (s0 <= 0.0 && raw <= 0.0 && dot(p - v_ctrl.xy, first) < 0.0) discard;
            if (s1 >= 1.0 && raw >= 1.0 && dot(p - v_end.xy, last) > 0.0) discard;
        }
    }
    float cov = clamp((half_w + 0.5 * soft - d) / max(soft, 1e-4), 0.0, 1.0) * clipped;
    if (cov <= 0.002) discard;
    if (feather > 0.01) {
        float fade = clamp((t - s0) * max(len * PX, 1e-3) / feather, 0.0, 1.0);
        cov *= fade * fade;
    }
    if (dashed && fract(t * len / period) > float(v_info.y) / 255.0) discard;
    vec4 c = v_ink * cov;
    if (c.a <= 0.0005) discard;
    o_color = feather > 0.01 ? dithered(c) : c;
}
#endif
#endif

// --- Triangles

#ifdef TRIANGLE
#ifdef VERTEX
layout(location = 0) in vec4 a_ab;
layout(location = 1) in vec2 a_c;
layout(location = 2) in vec4 a_ink_a;
layout(location = 3) in vec4 a_ink_b;
layout(location = 4) in vec4 a_ink_c;
layout(location = 5) in uvec4 a_info;
out vec2 v_pt;
flat out vec4 v_ab, v_ink_a, v_ink_b, v_ink_c, v_clip, v_clip_radii;
flat out vec2 v_c;
flat out uint v_flags;

void main() {
    v_pt = mix(min(a_ab.xy, min(a_ab.zw, a_c)) - 1.5, max(a_ab.xy, max(a_ab.zw, a_c)) + 1.5, corner());
    v_ab = a_ab; v_c = a_c; v_ink_a = a_ink_a; v_ink_b = a_ink_b; v_ink_c = a_ink_c; v_flags = a_info.y;
    clip_at(a_info.x, v_clip, v_clip_radii);
    gl_Position = place(v_pt);
}
#else
in vec2 v_pt;
flat in vec4 v_ab, v_ink_a, v_ink_b, v_ink_c, v_clip, v_clip_radii;
flat in vec2 v_c;
flat in uint v_flags;

// An edge that two triangles share belongs to one of them. One that ends the shape is smooth.
float edge(float d, vec2 e, float turn, bool shared) {
    if (!shared) return clamp(0.5 + d / (2.0 * SOFT), 0.0, 1.0);
    e *= turn;
    return d > 0.0 || (d == 0.0 && (e.y < 0.0 || (e.y == 0.0 && e.x > 0.0))) ? 1.0 : 0.0;
}

void main() {
    vec2 a = v_ab.xy, b = v_ab.zw, e0 = b - a, e1 = v_c - b, e2 = a - v_c;
    float area = cross2(e0, v_c - a), turn = area >= 0.0 ? 1.0 : -1.0;
    if (abs(area) < 1e-5) discard;
    float s0 = cross2(e0, v_pt - a), s1 = cross2(e1, v_pt - b), s2 = cross2(e2, v_pt - v_c);
    float cov = min(edge(turn * s0 / max(length(e0), 1e-5), e0, turn, (v_flags & 8u) != 0u),
        min(edge(turn * s1 / max(length(e1), 1e-5), e1, turn, (v_flags & 16u) != 0u), edge(turn * s2 / max(length(e2), 1e-5), e2, turn, (v_flags & 32u) != 0u)));
    cov *= clip_coverage(v_clip, v_clip_radii, v_pt);
    if (cov <= 0.0005) discard;
    vec3 w = max(vec3(s1, s2, s0) / area, vec3(0.0));
    w /= max(w.x + w.y + w.z, 1e-6);
    o_color = dithered((v_ink_a * w.x + v_ink_b * w.y + v_ink_c * w.z) * cov);
}
#endif
#endif

// --- Images, kept premultiplied

#ifdef IMAGE
#ifdef VERTEX
layout(location = 0) in vec4 a_rect;
layout(location = 1) in vec4 a_clip;
layout(location = 2) in vec4 a_uv;
layout(location = 3) in vec4 a_tint;
layout(location = 4) in uvec2 a_image;
out vec2 v_pt, v_uv;
flat out vec4 v_tint, v_clip, v_clip_radii;

void main() {
    v_pt = a_rect.xy + corner() * a_rect.zw;
    v_uv = mix(a_uv.xy, a_uv.zw, corner());
    v_tint = a_tint;
    clip_of(a_image.y, a_clip, v_clip, v_clip_radii);
    gl_Position = place(v_pt);
}
#else
in vec2 v_pt, v_uv;
flat in vec4 v_tint, v_clip, v_clip_radii;
uniform sampler2D u_image;

void main() {
    vec4 c = texture(u_image, v_uv) * v_tint * clip_coverage(v_clip, v_clip_radii, v_pt);
    if (c.a <= 0.0005) discard;
    o_color = c;
}
#endif
#endif

// --- Glyphs

#ifdef GLYPH
#ifdef VERTEX
layout(location = 0) in vec4 a_box;   // what is left of the run, in points
layout(location = 1) in vec4 a_place; // in pixels
layout(location = 2) in vec4 a_cell;  // in texels
layout(location = 3) in vec4 a_ink;
layout(location = 4) in uvec2 a_info; // the clip; where it lies in 1..2 (on light, on dark), colour in 4, the fade from 16 on
uniform sampler2D u_atlas;
out vec2 v_pt, v_uv;
flat out vec4 v_ink, v_clip, v_clip_radii;
flat out uint v_how;

void main() {
    // Between whole pixels the letter's edge reaches one further.
    vec2 grow = vec2(notEqual(fract(a_place), vec4(0.0)));
    vec2 lo = max(a_place.xy - grow, a_box.xy * PX), hi = min(a_place.xy + a_place.zw + grow, a_box.zw * PX);
    vec2 px = mix(lo, max(lo, hi), corner());
    v_pt = px / PX;
    v_uv = (a_cell.xy + (px - a_place.xy) / a_place.zw * a_cell.zw) / vec2(textureSize(u_atlas, 0));
    v_ink = a_ink;
    v_how = a_info.y;
    clip_at(a_info.x, v_clip, v_clip_radii);
    gl_Position = place(v_pt);
}
#else
in vec2 v_pt, v_uv;
flat in vec4 v_ink, v_clip, v_clip_radii;
flat in uint v_how;
uniform sampler2D u_atlas, u_pictures;

float light(float c) { return c <= 0.0031308 ? c * 12.92 : 1.055 * pow(c, 1.0 / 2.4) - 0.055; }
float linear(float c) { return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }

// Coverage that blends in linear light to what blending as seen would give on this ground, or thin letters grow fat.
float seen(float cov, float ink, float ground) {
    float under = linear(ground), span = ink - under;
    return abs(span) < 0.02 ? cov : clamp((linear(mix(ground, light(ink), cov)) - under) / span, 0.0, 1.0);
}

void main() {
    float left = clip_coverage(v_clip, v_clip_radii, v_pt);
    float feather = float(v_how >> 16u) / 64.0;
    if (feather > 0.0) left *= clamp(min(v_pt.y - v_clip.y, v_clip.y + v_clip.w - v_pt.y) / feather, 0.0, 1.0);
    if (left <= 0.0005) discard;
    if ((v_how & 4u) != 0u) {
        o_color = texture(u_pictures, v_uv) * (v_ink.a * left);
        return;
    }
    float cov = texture(u_atlas, v_uv).r;
    if (cov <= 0.002) discard;
    float ink = clamp(dot(v_ink.rgb / max(v_ink.a, 1e-6), vec3(0.2126, 0.7152, 0.0722)), 0.0, 1.0);
    uint ground = v_how & 3u;
    float on_light = ground == 2u ? 0.0 : seen(cov, ink, 0.94), on_dark = ground == 1u ? 0.0 : seen(cov, ink, 0.06);
    cov = ground == 1u ? on_light : ground == 2u ? on_dark : mix(on_light, on_dark, smoothstep(0.35, 0.65, light(ink)));
    o_color = v_ink * (cov * left);
}
#endif
#endif

// --- Whole pictures: smaller, softer, and out to the window

#if defined(SMALLER) || defined(SOFTER) || defined(LAYER) || defined(WINDOW)
#ifdef VERTEX
uniform vec4 u_to; // the part to draw, in the pixels of the target, whose size is in u_view
#ifdef WINDOW
uniform vec4 u_at;
#endif
out vec2 v_px;
void main() {
    v_px = u_to.xy + corner() * u_to.zw;
    gl_Position = place(v_px);
#ifdef WINDOW
    if (u_at.w > 0.0) gl_Position.y = -gl_Position.y; // a window's first row is its lowest
#endif
}
#else
in vec2 v_px;
#endif
#endif

#if defined(SMALLER) && defined(FRAGMENT)
uniform sampler2D u_from;
uniform vec4 u_part; // the source's size, and how much of it is filled
// Half as large. Four taps cover a square of four pixels each, so that nothing shimmers when what is behind moves.
void main() {
    vec2 at = v_px * 2.0, texel = 1.0 / u_part.xy, last = u_part.zw - 0.5;
    vec4 c = texture(u_from, min(at + vec2(-0.75, -0.75), last) * texel) + texture(u_from, min(at + vec2(0.75, -0.75), last) * texel)
        + texture(u_from, min(at + vec2(-0.75, 0.75), last) * texel) + texture(u_from, min(at + vec2(0.75, 0.75), last) * texel);
    o_color = c * 0.25;
}
#endif

#if defined(SOFTER) && defined(FRAGMENT)
uniform sampler2D u_from;
uniform vec4 u_part;
uniform vec4 u_blur; // the direction, and the width in pixels of the source
void main() {
    vec2 texel = 1.0 / u_part.xy, last = u_part.zw - 0.5;
    float k = 0.5 / (u_blur.z * u_blur.z), sum = 1.0;
    vec4 c = texture(u_from, v_px * texel);
    // Two pixels by one tap between them.
    for (float i = 1.0; i < u_blur.z * 3.0; i += 2.0) {
        float w0 = exp(-k * i * i), w1 = exp(-k * (i + 1.0) * (i + 1.0)), w = w0 + w1;
        vec2 by = u_blur.xy * (i + w1 / w);
        c += w * (texture(u_from, clamp(v_px + by, vec2(0.5), last) * texel) + texture(u_from, clamp(v_px - by, vec2(0.5), last) * texel));
        sum += 2.0 * w;
    }
    o_color = c / sum;
}
#endif

// --- Out to the window: round corners, the shadow, and colours as the screen wants them

#if defined(LAYER) && defined(FRAGMENT)
uniform sampler2D u_from;
uniform vec4 u_part; // where it begins to fade out, and over how many pixels, or 0
// Lays one of Blood's layers over the rest. Within a layer its colours mix in linear light, but macOS puts a layer on
// others as it is stored, and faint colours come out much brighter that way. What `draw` asks for counts on that.
void main() {
    vec4 c = texelFetch(u_from, ivec2(v_px), 0);
    float left = u_part.y > 0.0 ? 1.0 - 0.88 * clamp((v_px.y - u_part.x) / u_part.y, 0.0, 1.0) : 1.0;
    o_color = vec4(encode(c.rgb), c.a) * left;
}
#endif

#if defined(WINDOW) && defined(FRAGMENT)
uniform sampler2D u_from, u_behind;
uniform vec4 u_part;  // the frame's size and its margin in pixels, the corners in points
uniform vec4 u_shade; // the shadow's blur and strength, the dark line around
uniform vec4 u_at;    // where the frame lies in the picture behind it, and pixels of that per pixel; 0 without one
void main() {
    vec2 px = v_px - u_part.z, box = u_part.xy * 0.5 / PX, p = px / PX - box;
    bool square = u_part.w < 0.0;
    float d = square ? max(abs(p.x) - box.x, abs(p.y) - box.y) : rounded(p, box, u_part.w, true);
    float cov = clamp(0.5 - d / (2.0 * SOFT), 0.0, 1.0);
    vec4 c = vec4(0.0);
    if (cov > 0.0) {
        c = texelFetch(u_from, clamp(ivec2(px), ivec2(0), ivec2(u_part.xy) - 1), 0);
    }
    float shade = 0.0;
    if (cov < 1.0 && u_part.z > 0.0) {
        shade = soft_box(p - vec2(0.0, 0.3 * u_shade.x), box, max(u_part.w, 0.0), u_shade.x, square) * u_shade.y;
        shade = max(shade, u_shade.z * clamp(1.5 - d * max(PX, 1.0), 0.0, 1.0));
        // It is gone before the surface ends.
        vec2 edge = min(v_px, u_view.xy - v_px) / (0.35 * u_part.z);
        shade *= clamp(edge.x, 0.0, 1.0) * clamp(edge.y, 0.0, 1.0);
        shade = max(shade + noise(), 0.0);
    }
    o_color = c * cov + vec4(0.0, 0.0, 0.0, shade * (1.0 - cov));
    if (u_at.z > 0.0) o_color = vec4(o_color.rgb + texture(u_behind, (u_at.xy + px * u_at.z) / vec2(textureSize(u_behind, 0))).rgb * (1.0 - o_color.a), 1.0);
}
#endif

// --- Glass

#if (defined(GLASS) || defined(GLASS_PLAIN) || defined(GLASS_SHADOW)) && defined(FRAGMENT)
uniform vec4 u_optics[5]; // `Optics` in glass.h
#define BLACK     u_optics[0].x
#define WHITE     u_optics[0].y
#define CHROMA    u_optics[0].z
#define FILL      u_optics[0].w
#define CEILING   u_optics[1].xy
#define HAZE      u_optics[1].w
#define BEVEL     u_optics[2].x
#define BEND      u_optics[2].y
#define SPILL     u_optics[2].z
#define LINE      u_optics[2].w
#define GLOW      u_optics[3].x
#define SIDE      u_optics[3].y
#define CAST_BLUR u_optics[3].z
#define CAST      u_optics[3].w
#define FACE      u_optics[4]

// The way out to the nearest edge. It turns at once along the diagonals, but nothing bends or shines that deep.
vec2 outward(vec2 p, vec2 box, float r) {
    vec2 q = abs(p) - (box - r), n = q.x > 0.0 && q.y > 0.0 ? normalize(q) : q.x > q.y ? vec2(1.0, 0.0) : vec2(0.0, 1.0);
    return vec2(p.x < 0.0 ? -n.x : n.x, p.y < 0.0 ? -n.y : n.y);
}
#endif

#if defined(GLASS_SHADOW) && defined(FRAGMENT)
// Only around the glass, as what lies under it would show through.
void main() {
    vec2 box = v_rect.zw * 0.5, p = v_pt - (v_rect.xy + box);
    float r = min(corner_radius(p, v_radii), min(box.x, box.y)), d = rounded(p, box, r, (v_kind.y & 1u) != 0u);
    float cov = clamp(0.5 - d / (2.0 * SOFT), 0.0, 1.0);
    float shade = soft_box(p - vec2(0.0, 0.25 * CAST_BLUR), box, r, CAST_BLUR, false) * CAST;
    // An edge that faces sideways gets no light, but a dark line around it.
    float side = pow(abs(outward(p, box, r).x), 5.0), line = clamp(0.5 - (abs(d - 0.5) - 0.5) / (2.0 * SOFT), 0.0, 1.0);
    shade = max(shade, SIDE * side * line);
    o_color = vec4(0.0, 0.0, 0.0, max(shade + noise(), 0.0) * (1.0 - cov) * clamp(v_border.w, 0.0, 1.0) * clip_coverage(v_clip, v_clip_radii, v_pt));
}
#endif

#if (defined(GLASS) || defined(GLASS_PLAIN)) && defined(FRAGMENT)
uniform float u_panel; // 1 for the window itself: its corners are cut at the very end

#ifdef GLASS
uniform sampler2D u_sharp, u_soft;
uniform vec4 u_at;   // where the frame's points lie in what is behind: an offset and a scale
uniform vec4 u_part; // the size of the sharp picture, and pixels of the soft one per pixel of it; 0 without one

// A small picture drawn large again without its squares showing: a cubic B-spline out of four taps.
vec4 smoothly(sampler2D from, vec2 at) {
    vec2 size = vec2(textureSize(from, 0)), i = floor(at - 0.5) + 0.5, f = at - i;
    vec2 w0 = (1.0 - f) * (1.0 - f) * (1.0 - f) / 6.0, w1 = 2.0 / 3.0 - f * f * (1.0 - 0.5 * f), w3 = f * f * f / 6.0, w2 = 1.0 - w0 - w1 - w3;
    vec2 a = w0 + w1, b = w2 + w3, lo = (i - 1.0 + w1 / a) / size, hi = (i + 1.0 + w3 / b) / size;
    return (texture(from, lo) * a.x + texture(from, vec2(hi.x, lo.y)) * b.x) * a.y + (texture(from, vec2(lo.x, hi.y)) * a.x + texture(from, hi) * b.x) * b.y;
}

vec2 pixel(vec2 pt) { return clamp(u_at.xy + pt * u_at.zw, vec2(0.5), u_part.xy - 0.5); }
vec3 as_seen(vec4 c) { return c.rgb / max(c.a, 1e-4); }
const vec3 LUMA = vec3(0.2126, 0.7152, 0.0722);
#endif

void main() {
    vec2 box = v_rect.zw * 0.5, p = v_pt - (v_rect.xy + box);
    float least = min(box.x, box.y), r = min(corner_radius(p, v_radii), least), d = rounded(p, box, r, (v_kind.y & 1u) != 0u);
    float cov = (u_panel > 0.0 ? 1.0 : clamp(0.5 - d / (2.0 * SOFT), 0.0, 1.0) * clip_coverage(v_clip, v_clip_radii, v_pt)) * clamp(v_border.w, 0.0, 1.0);
    if (cov <= 0.0005) discard;
    vec2 n = outward(p, box, r);
    float deep = max(-d, 0.0), high = 2.0 * least, bevel = min(BEVEL * high, 20.0);
    vec3 c = FACE.rgb;
    float solid = FACE.a;
#ifdef GLASS
    if (SPILL >= 0.0) {
        // The edge is a dome a quarter of the height wide: at the very rim it shows what lies half the height further in.
        float t = clamp(1.0 - deep / max(bevel, 1e-3), 0.0, 1.0);
        vec2 from = v_pt - n * min(BEND * high, 60.0) * (1.0 - sqrt(max(1.0 - t * t, 0.0)));
        vec4 under = texture(u_sharp, pixel(from) / u_part.xy);
        c = as_seen(under);
        solid = under.a;
        if (u_part.z > 0.0) {
            // Half of it stays sharp on small glass. Words behind are held down to their surroundings either way.
            vec3 soft = as_seen(smoothly(u_soft, pixel(from) * u_part.z));
            c = mix(c, soft, mix(HAZE, 1.0, clamp((high - 64.0) / 96.0, 0.0, 1.0)));
            if (HAZE < 1.0) c = mix(c, FILL > 0.0 ? max(c, soft) : min(c, soft), 0.9);
            // The outermost point catches the colours just outside.
            if (SPILL > 0.0 && deep < 1.0 && u_panel == 0.0) c = mix(c, as_seen(smoothly(u_soft, pixel(v_pt + n * 16.0 * (1.0 - deep)) * u_part.z)), SPILL * (1.0 - deep));
        }
        float l = dot(c, LUMA), top = mix(CEILING.x, CEILING.y, clamp((high - 64.0) / 40.0, 0.0, 1.0));
        float straight = BLACK + (WHITE - BLACK) * l, now = BLACK + (WHITE - BLACK) * l * mix(1.0, top, l);
        c = clamp((straight + (c - l) * CHROMA) * now / max(straight, 1e-3), 0.0, 1.0);
        c = mix(c, vec3(1.0), FILL);
    }
#endif
    // The tint, then the light on it.
    c = mix(c, encode(v_fill.rgb / max(v_fill.a, 1e-4)), v_fill.a);
    solid = mix(solid, 1.0, v_fill.a);
    float up = n.y * n.y, line = clamp(0.5 - (abs(deep - 0.5) - 0.5) / (2.0 * SOFT), 0.0, 1.0);
    float light = LINE * line * (SPILL < 0.0 ? 1.0 : up * up * up * up) + GLOW * up * up * up * exp(-deep / (1.7 + 0.09 * bevel));
    light = clamp(light * v_border.x + v_shadow.x, -1.0, 1.0);
    c = mix(c, vec3(step(0.0, light)), abs(light));
    solid = mix(solid, 1.0, abs(light));
    vec4 glass = vec4(clamp(c + noise(), 0.0, 1.0) * solid, solid);
#ifdef GLASS
    // Laid over a copy of what is there, and not blended, as what is there may let the desktop through.
    o_color = cov < 1.0 ? mix(texture(u_sharp, (u_at.xy + v_pt * u_at.zw) / u_part.xy), glass, cov) : glass;
#else
    o_color = glass * cov;
#endif
}
#endif
