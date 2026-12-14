#ifndef FROG_SEA_GRID
#define FROG_SEA_GRID
#include "frame.glsl"
// Integer frequencies in z13 Mercator units. The oblique patch uses
// independent phases and cuts across the principal lattice. Its translation
// over a camera tile is exactly (3,-2) or (2,3), preserving periodicity
// across the dateline without repeating every large crest along one axis.
const int waveSide = 256;
const int waveBandsCount = 4;
const mat2 swellGrid = mat2(3.,-2.,2.,3.);
const float swellRate = sqrt(13.);
const vec4 oceanRepeats = vec4(8., 65., 523., swellRate);
vec4 seaPeriods() {
    return (TAU * 6371000. / 8192.) * max(.12, frame.globe.x) / oceanRepeats;
}
#endif
