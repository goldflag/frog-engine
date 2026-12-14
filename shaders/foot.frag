#version 450
#extension GL_GOOGLE_include_directive : require
#include "color.glsl"
layout(location = 0) in vec2 ground;
layout(location = 1) flat in vec4 steps;
layout(location = 2) flat in vec2 weight;
layout(location = 3) flat in float strength;
layout(location = 0) out vec4 color;

float contact(vec2 d) {
    vec2 r = vec2(d.x,max(abs(d.y)-.066,0.)) / vec2(.096,.107);
    return exp(-dot(r,r));
}
void main() {
    float soles = dot(vec2(contact(ground-steps.xy),contact(ground-steps.zw)),weight);
    vec2 area = ground / vec2(.328,.421);
    float ao = .218 * exp(-dot(area,area)) + .50 * soles;
    color = vec4(temporalScene ? vec3(.0004) : vec3(.0014), strength * min(.82,ao));
}
