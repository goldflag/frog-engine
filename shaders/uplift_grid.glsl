#ifndef FROG_UPLIFT_GRID
#define FROG_UPLIFT_GRID
#include "frame.glsl"

// Sixteen cells per z13 tile. Snap the sample lattice to the Mercator
// chart so the local mountain cap stays on the ridge during flight.
float upliftPitch() {
    return 305.748113 * max(.25,frame.globe.x);
}
vec2 upliftPhase() {
    return fract(frame.mercator.zw*16.);
}
#endif
