#version 450
#extension GL_GOOGLE_include_directive : require
#include "district.glsl"
layout(location = 0) in vec3 point;
layout(location = 1) in vec3 face;
layout(location = 2) in vec2 texcoord;
layout(location = 3) in uvec2 paint;
layout(location = 0) out vec3 origin;
layout(location = 1) flat out vec3 normal;
layout(location = 2) out vec3 uv;
layout(location = 3) flat out uvec3 style;
void main() {
    origin = point;
    normal = face;
    uv = vec3(texcoord, 0.);
    style = uvec3(paint.x, 245344131u, paint.y);
    gl_Position = gl_InstanceIndex == 1 ? shadowPosition(origin) : projectObject(origin);
}
