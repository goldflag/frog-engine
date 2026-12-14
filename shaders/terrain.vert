#version 450
#extension GL_GOOGLE_include_directive : require
#include "pages.glsl"
#include "district.glsl"

layout(location = 0) in vec4 grid;
layout(set = 0, binding = 1) uniform sampler2D heights;
layout(set = 0, binding = 4) uniform sampler2D detailHeight;
layout(location = 0) out vec3 worldPosition;
layout(location = 1) flat out float lodLevel;
layout(location = 2) out vec2 localOffset;
layout(location = 3) out vec2 geoDelta;

float streamedHeight(vec2 angle, float d) {
    float result = 0.;
    float parent = 1.;
    if (frame.stream.y > 0. && poleFade(angle) > 0.) {
        vec2 mt = mercatorOffset(angle);
        float lod = pageLimit(angle, max(frame.viewport.z, d / 1152.));
        for (int z = min(13, int(ceil(lod))); z >= 6 && parent > .0001; --z) {
            PageSample page;
            if (!lookup(mt, z, lod, page))
                continue;
            float alpha = page.weight * poleFade(angle);
            result += parent * alpha * textureLod(pageHeight, page.uv, 0.).r;
            parent *= 1. - alpha;
        }
    }
    if (parent > .0001)
        result += parent * textureLod(earthDEM, mapUV(angle), 0.).r;
    return result * 65535.;
}

void main() {
    // The outer band of each ring collapses onto the next lattice. Height and
    // imagery depend only on physical position, never on patch ownership.
    vec2 cell = grid.xy + vec2(gl_VertexIndex % 65, gl_VertexIndex / 65);
    float spacing = grid.z;
    vec2 phase = frame.grid.xy / spacing;
    vec2 vertex = floor(phase) + cell;
    vec2 delta = abs(vertex - phase);
    float ring = max(delta.x, delta.y);
    float altitudeMorph = smoothstep(.5, 1., frame.viewport.z / spacing);
    float morph = max(smoothstep(182., 250., ring), altitudeMorph);
    vec2 offset = mix(vertex, floor(vertex * .5) * 2., morph) * spacing - frame.grid.xy;
    vec3 n = groundNormal(offset);
    vec2 angle = angularDelta(n);
    vec2 p = chartLocation(angle);
    float weight = alpsWeight(p);
    float dist = length(offset);
    float d = max(abs(offset.x), abs(offset.y));
    float h = 0.;
    if (weight > 0.) {
        float mip = max(0., log2(max(1., d) / 7800.));
        h = textureLod(heights, p / frame.world.x + .5, mip).r * 65535.;
        float fine = swissWeight(p, dist);
        if (fine > 0.) {
            float detailMip = max(0., log2(max(1., d) / 2400.));
            h = mix(h, textureLod(detailHeight, p / frame.eye.w + .5, detailMip).r * 65535., fine);
        }
    }
    vec2 bay = bayPosition(angle);
    float city = bayWeight(bay);
    if (weight < 1. && city < 1.)
        h = mix(streamedHeight(angle, dist), h, weight);
    if (city > 0.)
        h = mix(h, bayHeight(bay, max(0., log2(max(1., d) / 2350.))), city);
    worldPosition = vec3(p.x, h, p.y);
    lodLevel = grid.w;
    geoDelta = angle;
    localOffset = offset;
    // Exact spherical sagitta without a subtraction of large world coordinates.
    float dip = dot(offset, offset) * frame.world.y / (1. + n.y);
    vec3 rel = vec3(offset.x, -dip - frame.eye.y, offset.y) + h * n;
    gl_Position = frame.viewProj * vec4(rel, 1.);
}
