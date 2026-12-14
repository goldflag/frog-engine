#ifndef FROG_PEDESTRIAN
#define FROG_PEDESTRIAN
#include "district.glsl"

// Instance layout and local bind-pose dimensions agree with pedestrians.cpp.
layout(location = 4) in vec4 root;
layout(location = 5) in vec4 body;
layout(location = 6) in vec4 trunk;
layout(location = 7) in vec4 leftLeg;
layout(location = 8) in vec4 rightLeg;
layout(location = 9) in vec4 feet;
layout(location = 10) in vec4 leftArm;
layout(location = 11) in vec4 rightArm;
layout(location = 12) in vec4 motion;
layout(location = 13) in uvec4 fabric;
layout(location = 14) in uvec4 detail;

const float hipY = .936, kneeY = .501, ankleY = .082;
vec2 rotor(float a) {
    return vec2(cos(a), sin(a));
}
vec2 rotatePair(vec2 p, vec2 cs) {
    return vec2(p.x * cs.x - p.y * cs.y, p.y * cs.x + p.x * cs.y);
}
vec2 slope() {
    return (vec2(fabric.zw >> 24) - 128.) / 350.;
}
vec2 anklePosition(vec4 angles) {
    return vec2(trunk.x, 0.) - .435 * angles.xy - .419 * angles.zw;
}
vec3 toChart(vec3 q) {
    q.xz = rotatePair(q.xz, body.xy);
    return root.xyz + q * root.w;
}
#endif
