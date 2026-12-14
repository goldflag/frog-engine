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
layout(location = 7) in float roll;
layout(location = 0) out vec3 origin;
layout(location = 1) flat out vec3 normal;
layout(location = 2) out vec3 uv;
layout(location = 3) flat out uvec3 style;
layout(constant_id = 0) const bool depthPass = false;
void main() {
    float h = positionHeading.w;
    vec3 side = vec3(cos(h), 0., sin(h));
    vec3 back = vec3(-sin(h) * cos(pitch), -sin(pitch), cos(h) * cos(pitch));
    vec3 up = cross(back, side);
    mat3 basis = mat3(side * cos(roll) + up * sin(roll), up * cos(roll) - side * sin(roll), back);
    origin = positionHeading.xyz + basis * point;
    normal = basis * face;
    uv = vec3(texcoord, point.y);
    style = uvec3((paint.x & 0x1000000u) != 0u ? tint : paint.x, tint, paint.y);
    // The shared object shader receives a flat face normal. Coach panels
    // have no texture, so interpolate their normal in the two free channels
    // by projecting the unit sphere from the underside of the chassis.
    if (paint.y == 27u || paint.y == 28u)
        uv.xy = normal.xz / max(.06, 1. + normal.y);
    // Keep lamp/beacon on the CPU so StreetLighting can find each pair.
    if (paint.y == 5u || paint.y == 6u) {
        if ((paint.x >> 25u) != 0u)
            style.z = 30u;
        else if ((tint & 0x80000000u) != 0u)
            style.z = 0u;
    }
    gl_Position = depthPass ? shadowPosition(origin) : projectObject(origin);
}
