#version 450
#extension GL_GOOGLE_include_directive : require
#include "district.glsl"
layout(location = 0) in vec4 source;
layout(location = 0) out vec2 uv;
layout(location = 1) flat out vec3 tint;
void main() {
    const vec2 corners[6] =
        vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    uv = corners[gl_VertexIndex];
    vec4 clip = projectObject(source.xyz);
    float dist = max(.5, clip.w);
    // Place the glow just in front of its housing. Buildings, the bridge
    // and the shore still occlude lamps on the far side.
    clip.z *= dist / max(.5, dist - 1.);
    float pixelSize = 2. * frame.upTan.w * dist / frame.viewport.y;
    float pixels = 4.6 + min(14., .47 / pixelSize);
    clip.xy += uv * pixels * (2. / frame.viewport.xy) * clip.w;
    float energy = (1. - smoothstep(-.115, .025, frame.sun.y)) * (1. - smoothstep(5500., 14000., dist));
    float haze = 1. / (1. + dist * .00037);
    vec3 lamp = source.w < 0. ? vec3(2.4, .042, .008) : vec3(1.55, 1.12, .55);
    tint = lamp * haze * energy * (mirrorPass ? 1.18 : 1.);
    gl_Position = clip;
}
