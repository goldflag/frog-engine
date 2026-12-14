#ifndef FROG_SWELL
#define FROG_SWELL
#include "frame.glsl"

// East, up and south at the camera. Reconstitute the same world point in
// each clipmap ring. All repeating textures divide the 8192 m origin period.
mat3 tangentToEarth() {
    vec2 longitude = frame.stream.xz;
    return mat3(vec3(-longitude.y, longitude.x, 0.), vec3(longitude * frame.globe.x, frame.globe.y),
                vec3(longitude * frame.globe.y, -frame.globe.x));
}
vec3 seaPoint(mat3 axes, vec2 offset, float normalY) {
    float dip = dot(offset, offset) * frame.world.y / (1. + normalY);
    return frame.surfaceOrigin.xyz + axes * vec3(offset.x, -dip, offset.y);
}
vec2 seaWind() {
    return dot(frame.wind.xy, frame.wind.xy) > .01 ? frame.wind.xy : vec2(.11, .02);
}

// Deep water dispersion, omega^2 = g |k|. An integer number of cycles per
// Earth-fixed origin period keeps the phase continuous at longitude 180,
// across tile edges and through camera origin shifts. Project each wave
// vector onto the tangent plane, weighting travelling modes by wind fetch.
// Return east/south height derivatives and elevation in metres.
vec3 wave(vec3 p, mat3 axes, vec2 wind, vec3 cycles, float amplitude, float fade) {
    vec3 k = cycles * (TAU / 8192.);
    vec2 direction = vec2(dot(k, axes[0]), dot(k, axes[2]));
    float weight = dot(direction, wind) / length(k);
    float omega = sqrt(9.81 * length(k));
    float phase = dot(k, p) - sign(weight) * omega * frame.wind.w;
    return vec3(cos(phase) * direction, sin(phase)) * (abs(weight) * amplitude * fade);
}
vec3 seaSwell(vec3 p, mat3 axes, vec2 wind, float rangeM) {
    // Attenuate the short modes first as vertex density falls. Fades are
    // continuous in world distance, including the overlap at every ring.
    float broad = 1. - smoothstep(1250., 3200., rangeM);
    float shortWave = 1. - smoothstep(520., 1420., rangeM);
    vec2 dir = normalize(wind);
    vec3 value = wave(p, axes, dir, vec3(76., 53., -87.), .22, broad);
    value += wave(p, axes, dir, vec3(34., 138., 79.), .17, broad);
    value += wave(p, axes, dir, vec3(202., -96., 53.), .13, shortWave);
    value += wave(p, axes, dir, vec3(-82., 175., 233.), .09, shortWave);
    return value * min(2.35, .22 + .088 * length(wind));
}

#endif
