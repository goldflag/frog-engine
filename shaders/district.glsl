#ifndef FROG_DISTRICT
#define FROG_DISTRICT
#include "frame.glsl"
layout(set = 0, binding = 13) uniform texture2D bayElevation;
layout(set = 0, binding = 26) uniform sampler bayLinear;
const float baySpan = 24576.;
vec2 bayPosition(vec2 angle) {
    return frame.bay.xy + angle * vec2(frame.bay.z, 6371000.);
}
float bayWeight(vec2 xy) {
    return frame.bay.w * (1. - smoothstep(10800., 12200., max(abs(xy.x), abs(xy.y))));
}
float bayHeight(vec2 xy, float lod) {
    return textureLod(sampler2D(bayElevation, bayLinear), xy / baySpan + .5, lod).r * 6553.5;
}
// Expand the two local angular deltas instead of subtracting Earth-sized
// floats. Third order is submillimetre over the chart's visible footprint.
vec3 relativePoint(vec3 p) {
    vec2 d = (p.xz - frame.site.xy) / vec2(frame.site.z, 6371000.);
    vec2 s = d * (1. - d * d * (1. / 6.));
    float cosLat = frame.globe.x * (1. - .5 * d.y * d.y) + frame.globe.y * s.y;
    vec2 q = vec2(s.x * cosLat, s.y - .5 * frame.globe.y * cosLat * d.x * d.x);
    vec2 xz = q * (6371000. + p.y);
    return vec3(xz.x, p.y - frame.eye.y - .5 * (6371000. + p.y) * dot(q, q), xz.y);
}
layout(constant_id = 1) const bool mirrorPass = false;
vec4 projectObject(vec3 p) {
    if (mirrorPass)
        p.y = -p.y;
    return frame.viewProj * vec4(relativePoint(p), 1.);
}
vec2 lightOffset(vec3 p) {
    return (p.xz - frame.shadow.xy - p.y * (frame.sun.xz / max(.05, frame.sun.y))) * frame.shadow.z;
}
float shadowDepth(float y) {
    return (y + 64.) / (frame.site.w == 1. ? 768. : 5120.);
}
vec4 shadowPosition(vec3 p) {
    return vec4(2. * lightOffset(p), shadowDepth(p.y), 1.);
}

struct Building {
    vec4 center;
    vec4 axes;
    uvec4 mesh;
    uint seed, paint;
    float base, floorY;
    vec4 roof;
};
layout(set = 0, binding = 20, std430) readonly buffer Buildings {
    Building buildings[];
};
layout(set = 0, binding = 23, std430) readonly buffer Trees {
    uvec2 crowns[];
};
vec2 crownXZ(uint pos) {
    return vec2(pos & 65535u, pos >> 16) * .375 - 12288.;
}
float crownHeight(uint traits) {
    return float(traits & 255u) * .25;
}
#endif
