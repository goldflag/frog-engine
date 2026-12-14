#ifndef FROG_LIGHT
#define FROG_LIGHT
#include "district.glsl"
layout(set = 0, binding = 18) uniform sampler2DShadow shadowMap;
float visibility(vec3 p, vec3 n) {
    if (frame.shadow.w == 0.)
        return 1.;
    vec2 offset = lightOffset(p);
    float blend = 1. - smoothstep(.405, .493, max(abs(offset.x), abs(offset.y)));
    if (blend <= 0.)
        return 1.;
    float bias = (.34 + 1.05 * (1. - abs(dot(frame.sun.xyz, n)))) / (3072. * frame.shadow.z);
    vec3 q = vec3(offset + .5, shadowDepth(p.y + bias));
    // A rotated tent over four hardware-filtered comparisons.
    vec2 d = vec2(.65, .22) / 3072.;
    float a = textureLod(shadowMap, q + vec3(d, 0.), 0.);
    float b = textureLod(shadowMap, q - vec3(d, 0.), 0.);
    float c = textureLod(shadowMap, q + vec3(-d.y, d.x, 0.), 0.);
    float e = textureLod(shadowMap, q + vec3(d.y, -d.x, 0.), 0.);
    return mix(1., (a + b + c + e) * .25, blend);
}
#endif
