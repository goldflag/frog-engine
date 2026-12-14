#version 450
#extension GL_GOOGLE_include_directive : require
#include "district.glsl"
#include "phenology.glsl"
#include "clock_hands.glsl"
#include "banner.glsl"
#include "observation_wheel.glsl"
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
    uint material = paint.y, tag = paint.y & 0xffff0000u;
    uint seed = 245344131u;
    if ((material & 0xfffffe00u) == 0x45590000u)
        turnWheel(origin, normal, texcoord, (material & 256u) != 0u);
    // Animated and floodlit meshes identify their assembly in the upper bits.
    // Restore the original finish for both the main and reflection passes.
    if (tag == 0x45590000u || tag == 0x43480000u || tag == 0x504d0000u || tag == 0x54420000u ||
        tag == 0x594f0000u || tag == 0x59430000u) {
        seed = tag;
        material &= 255u;
    }
    if(frame.site.w==4.){
        vec4 placement=atlas.landmarks[uint(gl_InstanceIndex)>>1u];
        origin.x*=placement.w;
        origin+=placement.xyz;
    }
    if (material == 33u)
        origin = clockPoint(origin, face, texcoord);
    // Smooth relief reuses the otherwise idle coordinates of matte paint.
    bool sculpted = paint.y == 0u && (paint.x & 0x50000000u) == 0x50000000u;
    bool smoothSkin = material == 47u && (paint.x >> 24u) == 0u;
    uv = sculpted || smoothSkin ? face : vec3(texcoord, 0.);
    if (material == 48u) {
        // Cylindrical chart coordinates and the centreline slope. The
        // heading is constant across the body, even on the sloping nose.
        float angle = float(paint.x >> 24u) * .0245436926;
        normal = vec3(sin(angle), 0., cos(angle));
        uv.z = dot(face, normal);
    }
    if (material == 35u || tag == 0x594f0000u)
        uv = point;
    if (material == 34u) {
        origin = banner(origin, normal, uv.xy);
        // A half-size ensign still carries the complete field.
        if (paint.x >> 24u == 1u) uv.xy *= 2.;
        if (tag == 0x504d0000u)
            uv.xy *= vec2(4.18, 2.20) / vec2(7.3152, 3.6576);
    }
    if (paint.y == 4u && (paint.x & 0x80000000u) != 0u) {
        // A stable tenant pattern for each landmark, shared by both passes.
        seed = (paint.x ^ (uint(gl_InstanceIndex) >> 1u)) * 0x9e3779b9u;
        seed ^= seed >> 16u;
    }
    if ((material == 40u && (face.y > .5 || paint.x >> 24u != 0u)) ||
        (material == 37u && paint.x >> 24u == 1u))
        uv = point;
    if (material == 41u) {
        // Adjacent ribbon sections share V in metres of drop. Transport
        // the highlights faster toward the foot of each falling jet.
        if (frame.season.y > 0.) {
            GrowingSeason s = growingSeason(0., vec2(0.));
            if (s.day < s.bud - 7. || s.day > s.peak + 20.) {
                gl_Position = vec4(0., 0., -1., 1.);
                return;
            }
        }
        float offset = float(paint.x >> 24u) * .553;
        float phase = offset + 14. * sqrt(max(.001, texcoord.y)) - frame.wind.w * 21.;
        origin.xz += min(1., texcoord.y) * (.008 + .006 * texcoord.y)
                     * vec2(sin(phase), cos(phase * .83));
        uv.z = phase;
    }
    uint rgb = paint.x;
    if (material == 39u && frame.season.y > 0.) {
        // The rank is constant for every vertex of a leaf. Drop whole
        // leaves from the camera, shadow, and water reflection together.
        float rank = float(rgb >> 24u) / 255.;
        GrowingSeason phase = growingSeason(0., vec2(0.));
        float age = phase.day - phase.peak + 9. - 18. * (rank - .5);
        float live = smoothstep(-13., 12., phase.day - phase.bud)
                     * (1. - smoothstep(1., 20., age));
        if (live < rank) {
            gl_Position = vec4(0., 0., -1., 1.);
            return;
        }
        vec3 green = vec3((rgb >> 16u) & 255u, (rgb >> 8u) & 255u, rgb & 255u);
        vec3 red = vec3(1.49, .43, .31) * green.g * (.76 + .34 * rank);
        uvec3 dye = uvec3(mix(green, red, smoothstep(-16., .0, age)) + .5);
        rgb = (dye.r << 16u) | (dye.g << 8u) | dye.b;
    }
    style = uvec3(rgb, seed, material);
    gl_Position = (gl_InstanceIndex & 1) == 1 ? shadowPosition(origin) : projectObject(origin);
}
