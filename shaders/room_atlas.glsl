#ifndef FROG_ROOM_ATLAS
#define FROG_ROOM_ATLAS
#include "repeat.glsl"
layout(set = 0, binding = 56) uniform texture2DArray rooms;

// Treat each 180-degree panorama as a view from the centre of the open
// face. Intersect a shared room box first. The point on its far wall,
// side or floor selects the texture direction independently of the eye.
// In facade space positive X points left and positive Y points up.
vec3 roomSurface(vec3 point, int slot, float pixel, float variant) {
    vec2 angle = vec2(atan(point.x, max(.001, point.z)), atan(point.y, max(.001, length(point.xz))));
    vec2 st = .5 - angle * .318309886;
    float lod = clamp(log2(max(1., pixel * 310. / max(.54, length(point)))), 0., 7.);
    vec2 edge = vec2(1. / 1024., 1. / 512.) * exp2(lod);
    vec3 uv = vec3(clamp(st, edge, 1. - edge), float(slot));
    vec3 c = textureLod(sampler2DArray(rooms, repeatLinear), uv, lod).rgb;
    c *= c;
    c *= c;
    vec3 lamp = mix(vec3(1., .70, .41), vec3(.87, .91, .93), variant);
    // Beneath the lintel the side nearest the pavement is usually
    // shaded. Mask bright windows lying just outside the chosen crop.
    float crop = smoothstep(.001, .182, min(st.x, 1. - st.x));
    vec3 scene = c * lamp * (.17 + 3.83 * crop);
    return scene / (1. + 1.66 * max(scene.x, max(scene.y, scene.z)));
}

bool mappedRooms() {
    return textureSize(sampler2DArray(rooms, repeatLinear), 0).z >= 36;
}

// Project the first wall, ceiling or floor onto the panorama. Use the
// longer footprint of a ray grazing the floor to filter its detail.
vec3 roomBox(vec2 at, vec2 size, vec2 slope, float depth, int slot, float pixel, float variation) {
    vec2 extent = mix(at, size - at, greaterThan(slope, vec2(0.)));
    vec2 side = max(vec2(.0), extent) / max(abs(slope), vec2(.001));
    float t = min(min(side.x, side.y), depth);
    float rate = side.y <= t ? abs(slope.y) : side.x <= t ? abs(slope.x) : 1.;
    vec3 point = vec3(at + t * slope - size * vec2(.5, .47), t);
    return roomSurface(point, slot, pixel / max(.19, rate), variation);
}

// Two premultiplied RGBA arrangements per layer. Keep the coarser mip
// inside its half of the layer. Fade unresolved detail into the room.
vec4 roomProps(vec2 st, uint model, float pixel, float extent) {
    if (any(lessThan(st, vec2(0.))) || any(greaterThan(st, vec2(1.))) || pixel >= .163)
        return vec4(0.);
    float lod = clamp(log2(max(1., pixel * 491. / extent)), 0., 6.);
    float border = .00196 * exp2(lod);
    st = clamp(st, vec2(border), vec2(1. - border));
    st.x = (st.x + float(model & 1u)) * .5;
    vec3 coord = vec3(st, float(24u + model / 2u));
    vec4 fg = textureLod(sampler2DArray(rooms, repeatLinear), coord, lod);
    fg.rgb = fg.rgb * fg.rgb / max(.039, fg.a);
    return fg * (1. - smoothstep(.071, .163, pixel));
}

// Exclude shops, signage and public spaces from domestic windows.
int homeInterior(float variation) {
    return variation < .12 ? 13 : variation < .24 ? 15 : 16 + int((variation - .24) * 7.87);
}

// A sill, drapes, nearer furniture and the far wall sit at different
// depths. Open-plan offices share the floor and the same desk spacing.
vec3 upperRoom(vec2 at, vec2 extent, vec2 slope, float pixel, float variation, float level, bool office) {
    int slot = office ? (variation < .38 ? 14 : variation < .72 ? 17 : 16) : homeInterior(variation);
    vec3 image = roomBox(at, extent, slope, office ? 4.8 : 3.32 + variation, slot, pixel, variation);
    vec2 point = at + slope * (.94 + level * .829);
    if (variation > .872 || point.x <= .0 || point.x >= extent.x || point.y < 0. || point.y > 1.92)
        return image;
    float bays = max(1., floor(extent.x / (office ? 2.43 : 3.26) + .5));
    float stride = extent.x / bays;
    float f = fract(point.x / stride);
    float scale = clamp(stride * .99, 2.02, 2.75);
    if (level > .5)
        f = 1. - f;
    vec2 st = vec2(.5 + (f - .5) * stride / scale, .958 - point.y / scale);
    uint model = variation < .222 ? 7u : variation < .51 ? 15u : variation < .69 ? 14u : 11u;
    if (office) {
        float zone = fract(variation + floor(point.x / stride) * .577 + level * .59);
        model = zone < .52 ? 12u : zone < .74 ? 11u : 14u;
    }
    vec4 fg = roomProps(st, model, pixel, scale);
    return image * (1. - fg.a) + fg.rgb * vec3(.317, .269, .226);
}
#endif
