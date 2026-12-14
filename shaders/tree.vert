#version 450
#extension GL_GOOGLE_include_directive : require
#include "district.glsl"

layout(location = 0) in uvec2 item;
layout(location = 0) out vec3 point;
layout(location = 1) out vec2 uv;
layout(location = 2) flat out uvec2 tile;
layout(location = 3) flat out vec3 right;
layout(location = 4) out vec3 local;
layout(location = 5) flat out float fade;
layout(location = 6) out vec3 cap;

const vec2 corners[6] =
    vec2[](vec2(-1., 0.), vec2(1., 0.), vec2(-1., 1.), vec2(1., 0.), vec2(1., 1.), vec2(-1., 1.));

float variation(float seed) {
    return fract(52.982 * fract(seed * .06711056));
}

void main() {
    uint vertex = uint(gl_VertexIndex) & 16383u;
    bool shadow = uint(gl_VertexIndex) >> 14 >= 16u;
    uint index = vertex / 6u;
    uvec2 tree = crowns[item.x];
    vec2 center = crownXZ(tree.x);
    float ground = uintBitsToFloat(item.y);
    vec3 base = vec3(center.x, ground, center.y);
    uint traits = tree.y;
    float height = crownHeight(traits);
    bool pine = (traits & 256u) != 0u;
    uint species = pine ? 8u + ((traits >> 10) & 3u) : ((traits >> 10) & 7u);
    float seed = float(traits >> 16);
    float radius = height * (pine ? .249 : .424) * (.8 + .42 * variation(seed));

    vec2 q = corners[vertex % 6u];
    vec3 toEye = vec3(frame.site.x, frame.eye.y, frame.site.y) - base;
    toEye.y -= .5 * height;
    float distanceM = length(toEye);
    vec3 dir = shadow ? frame.sun.xyz : toEye / max(.01, distanceM);
    float rank = seed * (1. / 65536.);
    fade = 1.;
    cap = vec3(0.);
    vec3 p;
    if (index < 3u) {
        // A complete, rooted silhouette persists through all levels. As the eye
        // rises the crown turns up to cover the space between vertical limbs.
        vec2 axis = length(dir.xz) < .001 ? vec2(0., 1.) : normalize(dir.xz);
        right = vec3(-axis.y, 0., axis.x);
        float tilt = smoothstep(.46, .91, dir.y);
        float baseHeight = -.055;
        float topHeight = 1.016;
        if (index > 0u) {
            float a = PI * (float(index) / 2. + variation(seed));
            right = vec3(cos(a), 0., sin(a));
            float end = 820. + 270. * rank;
            // Thin cards can otherwise form a distinct cross overhead.
            vec3 plane = vec3(right.z, 0., -right.x);
            float edge = smoothstep(.07, .28, abs(dot(dir, plane)));
            fade = edge * (1. - smoothstep(.64 * end, end, distanceM));
            topHeight -= .09 + .17 * tilt;
            tilt = 0.;
        }
        // Let the smaller, spatially distributed sprays take over as the eye
        // enters a crown. At trunk height the rooted silhouettes stay intact.
        if (!shadow) {
            vec3 offset = toEye - vec3(0., .17 * height, 0.);
            float inside = length(offset / vec3(radius, .44 * height, radius));
            fade *= smoothstep(.48, 1.05, inside);
        }
        // Sink the foot through the elevation grid. Only the principal
        // silhouette turns into a crown seen from above. Its top-down UVs
        // are tied to the chart axes, including directly under the camera.
        vec3 lateral = right * (q.x * radius);
        vec3 spine = vec3(0., mix(baseHeight, topHeight, q.y) * height, 0.);
        vec3 disk = lateral - vec3(axis.x, 0., axis.y) * ((q.y - .65) * 2.98 * radius);
        vec3 top = vec3(disk.x, .82 * height, disk.z);
        p = mix(spine + lateral, top, tilt);
        cap = vec3(.5 + .5 * disk.xz / radius, smoothstep(.18, .95, tilt));
    } else {
        // Near-only terminal sprays follow a spiral around the branch system.
        // The azimuth, growth height and crown density belong to this tree.
        float j = float(index);
        float layer = (j - 2.94 + .83 * variation(seed + j)) / 21.;
        float a = 2.399963 * j + seed * .015;
        vec3 radial = vec3(cos(a), 0., sin(a));
        right = vec3(-radial.z, 0., radial.x);
        const float starts[12] = float[](.25, .39, .20, .53, .38, .24, .30, .44, .13, .24, .10, .31);
        float low = starts[species];
        float y = mix(low + .072, .875, layer);
        float spread = pine ? (1. - .91 * layer) : sqrt(max(.01, 1. - pow(abs(1.83 * layer - .92), 2.)));
        float size = (.29 + .18 * variation(seed - j)) * radius;
        float depth = spread * radius * (.44 + .25 * variation(seed + 2.4 * j));
        if (pine)
            size *= mix(1.1, .34, layer);
        p = radial * depth + vec3(0., y * height, 0.);
        p += right * (q.x * size);
        float rise = pine ? 1.15 : 1.68;
        float slope = .48 + layer;
        p += (q.y - .5) * size * (vec3(0., rise, 0.) - radial * slope);
        species = pine ? 14u : (12u + (index & 1u));
        float end = 190. + 100. * rank;
        float edge = smoothstep(.045, .18, abs(dot(normalize(radial + vec3(0., slope / rise, 0.)), dir)));
        fade = edge * (1. - smoothstep(.67 * end, end, distanceM));
    }
    tile = uvec2(species, traits);
    if ((((traits >> 13) + index) & 1u) != 0u) {
        q.x = -q.x;
        right = -right;
    }
    uv = vec2(q.x * .5 + .5, q.y);
    local = p / vec3(radius, height, radius);
    point = base + p;
    gl_Position = shadow ? shadowPosition(point) : frame.viewProj * vec4(relativePoint(point), 1.);
}
