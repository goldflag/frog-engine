#ifndef FROG_CLOUD_PROJECTION
#define FROG_CLOUD_PROJECTION
#include "frame.glsl"

// Offset the sampling lattice once per frame. Use all positions on a cut
// or a direct render, where no previous view of the volume is available.
int cloudStride() {
    return frame.cloudHistory.w > 0. ? 2 : 1;
}
ivec2 cloudOffset() {
    int phase = int(frame.sampleInfo.w);
    return ivec2(phase, phase ^ (phase >> 1)) & (cloudStride()-1);
}
// A frozen exposure integrates independent samples. Move the entire
// half-resolution lattice with the projection jitter. In flight the
// lattice stays fixed so the history has a well-defined pixel centre.
vec2 cloudJitter() {
    return frame.metering.z > 0. ? frame.sampleInfo.xy : vec2(0.);
}
vec3 cloudRay(vec2 uv) {
    vec2 screen = uv * 2. - 1.;
    return normalize(frame.forwardTime.xyz + screen.x * frame.rightTan.w * frame.rightTan.xyz -
                     screen.y * frame.upTan.w * frame.upTan.xyz);
}
#endif
