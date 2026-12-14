#ifndef FROG_SEA
#define FROG_SEA
#include "sea_grid.glsl"
#include "repeat.glsl"
layout(set = 0, binding = 40) uniform texture2DArray seaSurface;

vec4 seaSample(vec2 mt, int band, int layer) {
    // The FFT starts at sample zero. Address texel centres, including the
    // half-texel either side of a periodic boundary.
    vec2 p = (band == 3 ? swellGrid * mt : mt * oceanRepeats[band]) + .5 / float(waveSide);
    return textureLod(sampler2DArray(seaSurface, repeatLinear), vec3(p, float(layer + band)), 0.);
}
vec4 longWaves(vec2 mt, int layer) {
    return seaSample(mt,0,layer) + seaSample(mt,3,layer);
}
float bayShelter(vec2 bay) {
    // Swell entering the Golden Gate rapidly loses energy past the headlands.
    return .67 * smoothstep(-8200., -1550., bay.x);
}
vec3 seaWeights(float shelter, float shore) {
    float open = 1. - shelter;
    // A short fetch cuts off swell first. Local wind still raises short
    // gravity waves and capillary ripples on a lake or tidal river.
    vec3 weight = vec3(open * open, 1. - .44 * shelter, 1. - .14 * shelter);
    return weight * (1. - smoothstep(.05,.56, shore) * vec3(.88, .67, .16));
}
#endif
