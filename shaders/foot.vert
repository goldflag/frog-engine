#version 450
#extension GL_GOOGLE_include_directive : require
#include "pedestrian.glsl"

layout(location = 0) out vec2 ground;
layout(location = 1) flat out vec4 steps;
layout(location = 2) flat out vec2 weight;
layout(location = 3) flat out float strength;

void main() {
    const vec2 corners[6] = vec2[](vec2(-1,-1),vec2(1,-1),vec2(1,1),
                                   vec2(-1,-1),vec2(1,1),vec2(-1,1));
    vec2 tilt = slope();
    ground = corners[gl_VertexIndex] * vec2(.54,.89);
    vec3 p = vec3(ground.x, .024 + dot(ground, vec2(tilt.y,-tilt.x)), ground.y);
    vec2 left = anklePosition(leftLeg), right = anklePosition(rightLeg);
    steps = vec4(-.094*body.z, left.y - .053, .094*body.z, right.y - .053);
    vec2 height = vec2(left.x, right.x) + vec2(left.y, right.y) * tilt.x;
    weight = 1. - smoothstep(vec2(.098),vec2(.192),height);
    float dist = distance(root.xyz,vec3(frame.site.x,frame.eye.y,frame.site.y));
    strength = motion.w * (1.-smoothstep(24.,67.,dist));
    gl_Position = strength > .005 ? projectObject(toChart(p)) : vec4(0.,0.,-1.,1.);
}
