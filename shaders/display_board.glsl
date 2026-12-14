#ifndef FROG_DISPLAY_BOARD
#define FROG_DISPLAY_BOARD
#include "shop_letters.glsl"
#include "billboards.glsl"

// The color field of a display board packs its graphic ID and physical
// width and height in centimetres. UV is signed, positive to the lower
// right. Curved and flat signs use the same continuous image.
// Platform entrance and directional signs. Keep graphics in physical
// proportions on a narrow transom as well as on the long canopy.
vec3 wayfinding(uint id, vec2 p, vec2 extent, float pixel) {
    vec2 q = p / extent.y;
    float aa = clamp(pixel / extent.y, .008, .34);
    float side = extent.x / extent.y;
    float arrow = stroke(q.y, .086, aa) * step(abs(q.x), .68);
    arrow = max(arrow, stroke(abs(q.y) - .74 + q.x, .115, aa) * step(.23, q.x));
    float symbol;
    if (id == 224u) {
        q.x += .5 * side;
        float train = rectangle(q, vec2(.637, .626), .24, aa);
        float windows = rectangle(q + vec2(.0, .139), vec2(.514, .208), .051, aa);
        float spots = ellipse(vec2(abs(q.x) - .366, q.y - .411), .102, aa);
        float track = stroke(abs(q.x) - .343 - .743 * (q.y - .53), .068, aa);
        symbol = max(train * (1. - max(windows, spots)), track * step(.52, q.y));
        arrow = stroke(q.y, .086, aa) * step(abs(q.x - side), .68);
        arrow = max(arrow, stroke(abs(q.y) - .74 + q.x - side, .114, aa) * step(.23, q.x - side));
    } else {
        q.x = abs(q.x) - .61 * side;
        float disk = ellipse(q, .659, aa);
        float shaft = stroke(q.y, .074, aa) * step(abs(q.x), .42);
        float head = stroke(abs(q.y) - .436 + q.x, .094, aa) * step(.071, q.x);
        symbol = disk * (1. - max(shaft, head));
    }
    return mix(vec3(.008, .094, .236), vec3(.86, .874, .81), max(arrow, symbol));
}

vec3 displayBoard(uint data, vec2 uv, float pixel, float night, vec3 light) {
    uint id = data >> 24u;
    vec2 extent = vec2(data & 4095u, (data >> 12u) & 4095u) * .005;
    vec2 p = uv * extent;
    float edge = min(extent.x - abs(p.x), extent.y - abs(p.y));
    float inset = smoothstep(.003, .037 + pixel, edge);
    vec3 trim = vec3(.029, .031, .043) * light;
    vec3 ink = vec3(.89, .855, .731);
    vec3 image;
    if (id >= 224u) {
        image = wayfinding(id, p, extent, pixel) * (light + vec3(.06 + .45 * night));
    } else if (id >= 128u) {
        uint seed = (id - 128u) * 16381u;
        image = programme(uv, extent, seed, pixel);
        vec2 cell = (p + extent) * vec2(.91, 1.62);
        vec2 gap = abs(fract(cell) - .5);
        float joints = stroke(max(gap.x, gap.y) - .5, .007, pixel);
        float tint = hash12(floor(cell));
        float pulse = .98 + .053 * tint - .18 * joints * (1. - smoothstep(.012, .13, pixel));
        // Daylight reflected by the protective glazing reduces the contrast
        // of LED graphics. Hot pixels dominate after sunset.
        float key = dot(image, vec3(.25,.64,.11));
        image = mix(image, vec3(key), .16 - .075 * night);
        image = (image + vec3(.008, .009, .011)) * pulse * (1.18 + .49 * night);
        image += trim * .48;
    } else {
        bool upright = extent.x * 1.34 < extent.y;
        uint family = id >> 4u;
        vec3 paper = signColor(family) * .88 + vec3(.041, .036, .029);
        if (family == 7u) ink = vec3(.011, .018, .038);
        bool latin = (family & 1u) != 0u;
        float logo = latin ? lettering(uv, id & 15u, extent, pixel, upright)
                           : kana(uv, id & 15u, pixel, upright, extent);
        float rule = stroke(edge - .058, .014, pixel) * (1. - smoothstep(.03, .22, pixel));
        vec3 graphic = mix(paper, ink, max(logo, .65 * rule));
        vec3 surface = graphic * (.83 + .16 * uv.y);
        image = surface * (.83 * light + vec3(.17 + 1.08 * night));
        image += ink * logo * (.14 + .38 * night);
    }
    return mix(trim, image, inset);
}
#endif
