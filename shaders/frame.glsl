#ifndef FROG_FRAME
#define FROG_FRAME
layout(set = 0, binding = 0, std140) uniform Frame {
    mat4 viewProj;
    vec4 eye, rightTan, upTan, forwardTime, sun, viewport, world;
    vec4 globe, grid, mercator, stream, surfaceOrigin;
    vec4 bay, site, shadow;
    vec4 sampleInfo, lastX, lastY, lastZ;
}
frame;
const float PI = 3.14159265359;
const float TAU = PI * 2.;
#endif
