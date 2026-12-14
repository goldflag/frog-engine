#version 450
#extension GL_GOOGLE_include_directive : require
#include "district.glsl"
layout(location = 0) in vec3 point;
layout(location = 1) in vec3 face;
layout(location = 2) in vec2 texcoord;
layout(location = 3) in uvec2 paint;
layout(location = 4) in vec4 positionHeading;
layout(location = 5) in float pitch;
layout(location = 6) in uint tint;
layout(location = 0) out vec3 origin;
layout(location = 1) flat out vec3 normal;
layout(location = 2) out vec3 uv;
layout(location = 3) flat out uvec3 style;
layout(constant_id = 0) const bool depthPass = false;
void main() {
    float h = positionHeading.w;
    vec3 side = vec3(cos(h), 0., sin(h));
    vec3 back = vec3(-sin(h) * cos(pitch), -sin(pitch), cos(h) * cos(pitch));
    mat3 basis = mat3(side, cross(back, side), back);
    origin = positionHeading.xyz + basis * point;
    normal = basis * face;
    uv = vec3(texcoord, 0.);
    style = uvec3((paint.x & 0x1000000u) != 0u ? tint : paint.x, tint, paint.y);
    gl_Position = depthPass ? shadowPosition(origin) : projectObject(origin);
    if ((depthPass || mirrorPass) && paint.y == 7u)
        gl_Position = vec4(0., 0., -1., 1.);
}
