#version 450
#extension GL_GOOGLE_include_directive : require
#include "atmosphere.glsl"
#include "light.glsl"
#include "leaves.glsl"

layout(location = 0) in vec3 point;
layout(location = 3) flat in vec3 right;
layout(location = 4) in vec3 local;
layout(location = 0) out vec4 color;

void main() {

    uint traits = tile.y;
    bool pine = (traits & 256u) != 0u;
    float seed = float((traits >> 17) & 255u) / 255.;
    vec3 rel = relativePoint(point);
    float dist = length(rel);
    float near = tile.x < 12u ? smoothstep(2.4, 6.7, dist) : smoothstep(1.4, 4., dist);
    vec3 bud = foliage(fade * near);
    vec3 ray = rel / dist;

    // A tree's crown has a broad shading gradient. Sprays carry their own
    // smaller normals and a local occlusion term baked from branch depth.
    vec2 tilt = bud.rg * 2. - 1.;
    vec3 shape = vec3(local.x, (local.y - .55) * (pine ? 1.5 : 2.3), local.z);
    vec3 detail = mix(right * tilt.x + vec3(0., tilt.y, 0.), vec3(tilt.x, 0., tilt.y), cap.z);
    vec3 n = normalize(shape * .81 + detail + vec3(0., .39, 0.) - ray * .55);
    float wood = 1. - smoothstep(.12, .216, bud.b);
    float cavity = clamp((bud.b - .075) * 1.85, .245, 1.32);
    vec3 pigment = mix(vec3(.041, .070, .028), vec3(.101, .127, .039), seed);
    if (pine)
        pigment = mix(vec3(.015, .038, .026), vec3(.058, .092, .041), seed);
    pigment = mix(pigment, vec3(.114, .080, .047), wood);
    float visibilityToSun = visibility(point, n);
    float forward = max(0., dot(ray, frame.sun.xyz));
    float transmission = (.12 + .28 * forward * forward) * (1. - wood);
    float diffuse = max(.0, dot(n, frame.sun.xyz));
    vec3 sun = sunlight(.001 * point.y) * (.12 + diffuse * .82 + transmission);
    vec3 sky = skylight() * vec3(1.45, 1.24, .95) * (.73 + .27 * n.y);
    vec3 light = sky + sun * mix(.18, 1., visibilityToSun);
    float ambient = mix(.73, 1., smoothstep(.19, .88, local.y));
    vec3 result = pigment * light * ambient * mix(cavity, .78, wood);
    color = displayColor(aerialPerspective(result, ray, .001 * dist, .001 * point.y));
}
