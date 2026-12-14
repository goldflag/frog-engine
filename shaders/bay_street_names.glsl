#ifndef FROG_BAY_STREET_NAMES
#define FROG_BAY_STREET_NAMES
#include "city_surface.glsl"
#include "shop_font.glsl"

// Optional NAM1 section between the indexed lines and the page directory.
// Each pair of lines shares two 16-bit indices. A label uses five words,
// with a count byte followed by up to 19 printable ASCII glyphs.
uint bayLabel(uint id) {
    if (atlas.geometry.y == 0u || id >= streetData[2])
        return 0u;
    uint count = streetData[2];
    uint start = 8u + count * 5u;
    if (streetData[3] == start)
        return 0u;
    uint index = (streetData[start + 2u + id / 2u] >> (16u * (id % 2u))) & 65535u;
    if (index == 0u)
        return 0u;
    return start + 2u + (count + 1u) / 2u + 5u * (index - 1u);
}

// Coordinates are metres from the centre of the text field, x right and
// y down. Use the same signed-distance atlas as the shop signs. The
// second component is the relief of an impression in wet concrete.
vec2 bayInscription(uint id, vec2 p, vec2 halfSize, float pixel, bool pressed) {
    if (pixel > halfSize.y || any(greaterThan(abs(p), halfSize)))
        return vec2(0.);
    uint word = bayLabel(id);
    if (word == 0u)
        return vec2(0.);
    uint count = streetData[word] & 255u;
    float advance = min(2. * halfSize.x / float(count), halfSize.y * 1.45);
    float height = min(2. * halfSize.y, 1.65 * advance);
    float u = p.x / advance + .5 * float(count);
    float v = p.y / height;
    if (u < 0. || u >= float(count) || abs(v) >= .5)
        return vec2(0.);
    uint i = 1u + uint(u);
    uint c = (streetData[word + i / 4u] >> (8u * (i % 4u))) & 255u;
    if (c == 32u)
        return vec2(0.);
    uint cell = c - 32u;
    vec2 start = 64. * vec2(cell % 16u, cell / 16u);
    float shift = c == 73u ? 15. : c == 77u ? 28. : 23.;
    vec2 point = vec2(fract(u) - .5, v);
    if (pressed) {
        float offset = fract(float((id % 71u) * 37u + i * 13u) * .61803399) - .5;
        point += vec2(v, 1.) * offset * .054;
    }
    vec2 at = start + vec2(shift, 29.) + point * 39.;
    float sdf = textureLod(shopFont, at / vec2(1024., 512.), 0.).r - .50;
    float aa = clamp(1.64 * pixel / advance, .038, .49);
    float edge = smoothstep(-aa, aa, sdf);
    float relief = 0.;
    if (pressed) {
        float side = textureLod(shopFont, (at + vec2(1.1, 1.4)) / vec2(1024., 512.), 0.).r - .50;
        relief = smoothstep(-aa, aa, side) - edge;
    }
    return vec2(edge, relief) * (1. - smoothstep(.23, .76, pixel / advance));
}

float bayStreetName(uint id, vec2 p, vec2 halfSize, float pixel) {
    return bayInscription(id, p, halfSize, pixel, false).x;
}
#endif
