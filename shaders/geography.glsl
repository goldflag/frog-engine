#ifndef FROG_GEOGRAPHY
#define FROG_GEOGRAPHY
#include "frame.glsl"
layout(set = 0, binding = 6) uniform sampler2D earthDEM;
layout(set = 0, binding = 7) uniform sampler2D earthPhoto;
layout(set = 0, binding = 8) uniform sampler2D earthClouds;

// East, up, south relative to the eye. Each position is on the sphere, even
// where the projected terrain mesh meets the analytical globe.
vec3 groundNormal(vec2 offset) {
    vec2 xz = offset * frame.world.y;
    return vec3(xz.x, sqrt(max(0., 1. - dot(xz, xz))), xz.y);
}
vec2 globalUV(vec3 n) {
    float x = n.y * frame.globe.x + n.z * frame.globe.y;
    float north = n.y * frame.globe.y - n.z * frame.globe.x;
    return vec2(frame.globe.z + atan(n.x, x) / TAU, .5 - atan(north, length(vec2(x, n.x))) / PI);
}
// Signed longitude and southward latitude deltas. Avoid subtracting two
// almost equal latitudes when working within metres of the camera.
vec2 angularDelta(vec3 n) {
    float cosLat = frame.globe.x, sinLat = frame.globe.y;
    float x = n.y * cosLat + n.z * sinLat;
    float h = length(vec2(x, n.x));
    float d = x > 0. ? n.x * n.x / max(h + x, 1.e-10) : h - x;
    return vec2(atan(n.x, x), atan(n.z + d * sinLat, n.y + d * cosLat));
}
vec2 mapUV(vec2 angle) {
    return frame.globe.zw + angle / vec2(TAU, PI);
}
// Some high-resolution mosaics use a uniform desaturated fill over the
// open sea. Require zero relief in both elevation sources and the dark
// blue signature of the global basemap; never let a fill colour flatten
// the wave geometry or bleed through the surface shading.
float deepOcean(vec2 angle, float h) {
    if (h >= .5)
        return 0.;
    vec2 uv = mapUV(angle);
    float basin = textureLod(earthDEM, uv, 0.).r * 65535.;
    vec3 deep = textureLod(earthPhoto, uv, 0.).rgb;
    return (1. - smoothstep(.0, .5, h + basin)) *
           (1. - smoothstep(.006, .021, deep.r + .5 * deep.g)) *
           smoothstep(.0004, .003, deep.b - deep.r);
}
vec2 chartLocation(vec2 angle) {
    return frame.eye.xz + angle * vec2(frame.grid.z, 1. / frame.world.y);
}
float alpsWeight(vec2 p) {
    return frame.grid.w * (1. - smoothstep(49000., 63000., max(abs(p.x), abs(p.y))));
}
float swissWeight(vec2 p, float dist) {
    if (frame.eye.w <= 0.)
        return 0.;
    return (1. - smoothstep(9900., 12000., max(abs(p.x), abs(p.y)))) * (1. - smoothstep(9000., 20000., dist));
}
float terrainReach() {
    return min(800000., 150000. + 1.5 * frame.eye.y);
}
#endif
