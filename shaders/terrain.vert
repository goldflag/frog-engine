#version 450
#extension GL_GOOGLE_include_directive : require
#include "wave_mask.glsl"

layout(location = 0) in vec4 grid;
layout(location = 0) out vec3 worldPosition;
layout(location = 1) flat out float lodLevel;
layout(location = 2) out vec2 localOffset;
layout(location = 3) out vec2 geoDelta;

void main() {
    // The outer band of each ring collapses onto the next lattice. Height and
    // imagery depend only on physical position, never on patch ownership.
    vec2 cell = grid.xy + vec2(gl_VertexIndex % 65, gl_VertexIndex / 65);
    float spacing = grid.z;
    vec2 phase = frame.grid.xy / spacing;
    vec2 vertex = floor(phase) + cell;
    vec2 delta = abs(vertex - phase);
    float ring = max(delta.x, delta.y);
    float altitudeMorph = smoothstep(.5, 1., max(frame.viewport.z,frame.ocean.y) / spacing);
    float morph = max(smoothstep(182., 250., ring), altitudeMorph);
    vec2 offset = mix(vertex, floor(vertex * .5) * 2., morph) * spacing - frame.grid.xy;
    vec3 n = groundNormal(offset);
    vec2 angle = angularDelta(n);
    vec2 p = chartLocation(angle);
    float h = terrainHeight(offset, angle, p);
    float dist = length(offset);
    worldPosition = vec3(p.x, h, p.y);
    // Keep the reference plane and undeformed coordinates for material and
    // shoreline lookup. Wave normals live on exactly this parametric domain.
    vec3 shift = vec3(0.);
    float reach = length(vec3(offset, frame.eye.y));
    if (frame.ocean.x > 0. && h < .55 && alpsWeight(p) == 0. && reach < 3650.) {
        vec2 mt = mercatorOffset(angle);
        vec2 shoal;
        vec3 w = waveMask(angle, mt, h, shoal);
        if (w.z > .001) {
            // Attenuate each band by world distance so collapsed vertices
            // on either side of a clipmap transition still coincide.
            vec3 wave = longWaves(mt, 0).xyz * w.x * (1. - smoothstep(1100., 3650., reach));
            if (reach < 340.)
                wave += seaSample(mt, 1, 0).xyz * w.y * (1. - smoothstep(78., 340., reach));
            shift = wave.yxz;
            shift.y += shoal.x * (1. - smoothstep(610., 1620., reach));
            // Leave room for an observer looking across the sea at eye level.
            float clearance = max(.3, frame.eye.y * .78);
            shift.y = mix(min(shift.y, clearance), shift.y, smoothstep(2., 22., dist));
        }
    }
    lodLevel = grid.w;
    geoDelta = angle;
    localOffset = offset;
    // Exact spherical sagitta without a subtraction of large world coordinates.
    float dip = dot(offset, offset) * frame.world.y / (1. + n.y);
    vec3 rel = vec3(offset.x, -dip - frame.eye.y, offset.y) + h * n + shift;
    gl_Position = frame.viewProj * vec4(rel, 1.);
}
