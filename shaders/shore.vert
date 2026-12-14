#version 450
#extension GL_GOOGLE_include_directive : require
#include "district.glsl"
layout(location = 0) out vec3 origin;
layout(location = 1) flat out vec3 normal;
layout(location = 2) out vec3 uv;
layout(location = 3) flat out uvec3 style;
void main() {
    // Reuse sixteen terrain patches for the shape of the distant hills.
    vec2 tile = vec2(gl_InstanceIndex % 4, gl_InstanceIndex / 4);
    vec2 cell = vec2(gl_VertexIndex % 65, gl_VertexIndex / 65);
    vec2 p = (tile * 64. + cell - 128.) * (baySpan / 256.);
    origin = vec3(p.x, bayHeight(p, 2.), p.y);
    normal = vec3(0., 1., 0.);
    uv = vec3(0.);
    style = uvec3(0u, 0u, 20u);
    gl_Position = frame.viewProj * vec4(relativePoint(origin * vec3(1., -1., 1.)), 1.);
}
