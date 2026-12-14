#ifndef FROG_RELIEF_GRID
#define FROG_RELIEF_GRID
#include "frame.glsl"

// In the first light-space axis, increasing x moves away from the
// source. The second axis runs along an isosolar contour. Anchor texels
// to the local Mercator chart to avoid swimming during low flight.
mat2 reliefAxes() {
    vec2 x = -beamDirection().xz;
    x = dot(x,x)>.00001 ? normalize(x) : vec2(1.,0.);
    return mat2(x,vec2(-x.y,x.x));
}
float reliefPitch(int layer) {
    return layer==0 ? 13. : 74.;
}
vec2 reliefPhase(mat2 axes,float pitch) {
    vec2 camera = frame.mercator.zw*(4891.97*frame.globe.x);
    return fract((camera*axes)/pitch);
}
#endif
