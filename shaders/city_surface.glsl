#ifndef FROG_CITY_SURFACE
#define FROG_CITY_SURFACE
#include "city_pages.glsl"
#include "pages.glsl"

// One slot holds a 512-square surface lookup followed by up to 32768
// packed line records. A validated slot and a zero line sentinel keep
// incomplete pages out of the query while the worker queue is refilling.
layout(set = 0, binding = 35, std430) readonly buffer StreetData {
    uint streetData[];
};
const uint streetStride = 393216u;
uint surfaceSample(uint slot, ivec2 pixel) {
    uvec2 p = uvec2(clamp(pixel, ivec2(0), ivec2(511)));
    return streetData[atlas.geometry.y + slot * streetStride + p.x + p.y * 512u];
}
float mapPitch() {
    // Width of one 512th of a z14 Earth tile, in tangent-plane metres.
    return max(.06, frame.globe.x * (6371000. * TAU / 8388608.));
}
uint cityRoof(vec2 mt) {
    uint slot = vectorPage(mt);
    if (slot == missingPage)
        return 0u;
    return surfaceSample(slot, ivec2(fract(mt) * 512.)) >> 16u;
}

struct RoadPoint {
    float along;
    float across;
    float radius;
    float edge;
    vec2 forward;
    uint style;
    uint seed;
    vec2 outward;
    float start;
    float inside;
};
float pavementSide(RoadPoint lane) {
    return (lane.style & (8192u | 16384u | 32768u)) != 0u ? .5 : lane.radius < 1.6 ? .48 : 3.65;
}
vec2 streetEnd(uint value) {
    return vec2(value & 65535u, value >> 16u) / 64. - 128.;
}

void visitStreet(inout RoadPoint best, inout vec3 other, uint slot, uint id, vec2 p, float pitch) {
    if (id == 0u || id > 32768u)
        return;
    uint i = atlas.geometry.y + slot * streetStride + 262144u + (id - 1u) * 4u;
    vec2 a = streetEnd(streetData[i]);
    vec2 d = streetEnd(streetData[i + 1u]) - a;
    uint traits = streetData[i + 2u];
    float halfWidth = float(traits & 4095u) * .005;
    float len = length(d);
    vec2 axis = d / max(len, .0001);
    vec2 delta = p - a;
    float t = dot(delta, axis);
    vec2 lateral = delta - clamp(t, 0., len) * axis;
    float edge = length(lateral) * pitch - halfWidth;
    // Blend corner returns only where two urban carriageways meet,
    // never between the adjacent segments of an ordinary curve.
    vec2 outwards = lateral / max(.0001, length(lateral));
    bool roll = abs(dot(best.forward, axis)) < .8 && best.radius >= 3.7 && halfWidth >= 3.7 &&
                ((best.style | traits) & 57344u) == 0u;
    // Narrow mapped paths also run parallel to many kerbs. They may
    // meet the footway, but cannot punch holes in it or in the street.
    float bias = (halfWidth < 1.35 ? 3.1 : 0.) - (best.radius < 1.35 ? 3.1 : 0.);
    if (edge + bias >= best.edge) {
        if (roll && edge < other.x)
            other = vec3(edge, outwards);
        return;
    }
    if (roll)
        other = vec3(best.edge, best.outward);
    best.outward = outwards;
    best.start = t * pitch;
    best.inside = min(t, len - t) * pitch;
    best.edge = edge;
    best.radius = halfWidth;
    best.across = dot(delta, vec2(-axis.y, axis.x)) * pitch;
    best.along = t * pitch + float(traits >> 16u) / 64.;
    best.forward = axis;
    best.style = traits;
    best.seed = streetData[i + 3u];
}

RoadPoint nearbyStreet(vec2 mt, out float plaza) {
    plaza = 0.;
    RoadPoint best = RoadPoint(0., 0., 0., 1.e4, vec2(1., 0.), 0u, 0u, vec2(0., 1.), 0., 0.);
    vec3 other = vec3(1.e4, 0., 1.);
    uint slot = vectorPage(mt);
    if (slot == missingPage)
        return best;
    float pitch = mapPitch();
    vec2 p = fract(mt) * 512.;
    // Resolve the exact nearest segment across a bend or junction instead
    // of interpolating signed distances with opposite tangent directions.
    ivec2 base = ivec2(floor(p - .5));
    uvec4 packed = uvec4(surfaceSample(slot, base), surfaceSample(slot, base + ivec2(1, 0)),
                         surfaceSample(slot, base + ivec2(0, 1)), surfaceSample(slot, base + ivec2(1)));
    // A non-building may carry the pedestrian area swatch, including
    // where there are no centre lines. Missing data has zero coverage.
    uvec4 roof = packed >> 16u;
    uvec4 area = mix(roof, uvec4(0u), greaterThan(roof, uvec4(31u)));
    uint swatch = max(max(area.x, area.y), max(area.z, area.w));
    if (swatch > 0u) {
        best.seed = (swatch & 7u) << 8u;
        vec4 amount = vec4(area >> 3u) / 3.;
        vec2 f = fract(p - .5);
        plaza = smoothstep(.14, .74, mix(mix(amount.x, amount.y, f.x), mix(amount.z, amount.w, f.x), f.y));
    }
    packed &= 65535u;
    uint a = packed.x, b = packed.y, c = packed.z, d = packed.w;
    visitStreet(best, other, slot, a, p, pitch);
    if (b != a)
        visitStreet(best, other, slot, b, p, pitch);
    if (c != a && c != b)
        visitStreet(best, other, slot, c, p, pitch);
    if (d != a && d != b && d != c)
        visitStreet(best, other, slot, d, p, pitch);
    if (other.x < 3.1 && best.edge > -1.2 && best.edge < 2.8) {
        float blend = clamp(1. - (other.x - best.edge) / 2.87, 0., 1.);
        float near = smoothstep(-1.2, -.39, best.edge) * (1. - smoothstep(1.35, 2.8, best.edge));
        best.edge -= .7175 * blend * blend * near;
        best.outward = mix(best.outward, other.yz, .5 * blend * near);
    }
    return best;
}

RoadPoint nearbyStreet(vec2 mt) {
    float unused;
    return nearbyStreet(mt, unused);
}
#endif
