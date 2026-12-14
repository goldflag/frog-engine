#ifndef FROG_FRAME
#define FROG_FRAME
layout(set = 0, binding = 0, std140) uniform Frame {
    mat4 viewProj;
    vec4 eye, rightTan, upTan, forwardTime, sun, viewport, world;
    vec4 globe, grid, mercator, stream, surfaceOrigin;
    vec4 bay, site, shadow;
    vec4 sampleInfo, lastX, lastY, lastZ;
    vec4 weather, wind, advection, lightning, ocean, metering, cloudHistory, scud;
    vec4 flashCenters[4];
    vec4 survey, celestial, moon, mirrorView, season;
    vec4 catalogEast, catalogUp, catalogSouth, moonPrime, moonPole;
}
frame;
// Only the local directional passes share a light. Keep the true
// solar direction for exposure, city lamps, weather and the globe.
vec3 beamDirection() {
    return frame.celestial.z > 0. ? frame.moon.xyz : frame.sun.xyz;
}
// Select after a full std140 row load. Dynamic component loads through
// a UBO array can select a neighbouring cell on KosmicKrisp, even when
// SPIR-V reports the correct row offsets (notably the SFO runway grid).
uint tableLane(uvec4 row, uint i) {
    return i==0u ? row.x : i==1u ? row.y : i==2u ? row.z : row.w;
}
float tableLane(vec4 row, uint i) {
    return i==0u ? row.x : i==1u ? row.y : i==2u ? row.z : row.w;
}
const float PI = 3.14159265359;
const float TAU = PI * 2.;
#endif
