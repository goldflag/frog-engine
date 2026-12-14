#version 450
#extension GL_GOOGLE_include_directive : require
#include "district.glsl"
layout(location = 0) in uvec2 item;
layout(set = 0, binding = 21, std430) readonly buffer Points {
    vec2 points[];
};
layout(set = 0, binding = 22, std430) readonly buffer Indices {
    uint indices[];
};
layout(location = 0) out vec3 origin;
layout(location = 1) flat out vec3 normal;
layout(location = 2) out vec3 uv;
layout(location = 3) flat out uvec3 style;

vec2 corner(Building b, uint i, bool box) {
    if (!box)
        return points[b.mesh.x + i];
    vec2 u = b.axes.xy * b.axes.z;
    vec2 v = vec2(-b.axes.y, b.axes.x) * b.axes.w;
    return b.center.xz + ((i == 1u || i == 2u) ? u : -u) + (i >= 2u ? v : -v);
}
const uint wallCorners[6] = uint[](0, 2, 1, 1, 2, 3);
const uint roofCorners[6] = uint[](0, 2, 1, 0, 3, 2);
const uint gables[18] = uint[](0, 4, 1, 1, 4, 5, 2, 5, 3, 3, 5, 4, 0, 3, 4, 1, 5, 2);

// Roof attachments use the same local basis and seed at every distance.
// Five boxes make an elevator housing, a bank of condensers and two ducts.
void mechanical(Building b, uint vertex, bool depthPass) {
    uint boxId = vertex / 30u;
    float r = b.roof.z;
    vec3 halfSize;
    vec2 center;
    float variety = float((b.seed >> 7) & 255u) / 255.;
    uint kind = 14u;
    if (boxId == 0u) {
        halfSize = vec3(.393 * r, clamp(r * .138, .48, 2.6), (.23 + .15 * variety) * r);
        center = vec2(-.24, -.14) * r;
    } else if (boxId == 1u || boxId == 2u) {
        halfSize = vec3(.18 * r, .066 * r, .18 * r);
        center = vec2(.51, boxId == 1u ? .10 : -.33) * r;
        kind = 15u;
    } else if (boxId == 3u) {
        halfSize = vec3(.57 * r, .045 * r, .067 * r);
        center = vec2(-.028, .4) * r;
    } else {
        halfSize = vec3(.063 * r, .037 * r, .21 * r);
        center = vec2(-.33, .27) * r;
    }
    uint v = vertex % 30u;
    uint side = v / 6u;
    vec2 plane;
    float height;
    vec3 n;
    const vec2 corners[4] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, 1));
    if (side < 4u) {
        uint cornerId = wallCorners[v % 6u];
        vec2 a = corners[side], c = corners[(side + 1u) % 4u];
        plane = (cornerId & 1u) == 0u ? a : c;
        height = cornerId < 2u ? 0. : 1.;
        n = vec3(c.y - a.y, 0., a.x - c.x) * .5;
    } else {
        plane = corners[roofCorners[v - 24u]];
        n = vec3(0., 1., 0.);
        height = 1.;
    }
    mat2 axes = mat2(b.axes.xy, vec2(-b.axes.y, b.axes.x));
    vec2 offset = axes * (center + plane * halfSize.xz);
    vec2 position = b.roof.xy + offset;
    origin = vec3(position.x, b.center.y + height * 2. * halfSize.y - .03, position.y);
    normal = n;
    normal.xz = axes * n.xz;
    uv = vec3(plane, height);
    style = uvec3(0xaaa499u, b.seed, kind);
    gl_Position = depthPass ? shadowPosition(origin) : projectObject(origin);
}

void main() {
    uint vertex = uint(gl_VertexIndex) & 16383u;
    uint bin = uint(gl_VertexIndex) >> 14;
    bool box = (bin & 15u) == 0u;
    Building b = buildings[item.x];
    if ((bin & 15u) == 15u) {
        mechanical(b, vertex, bin >= 16u);
        return;
    }
    uint n = box ? 4u : b.mesh.y;
    bool gable = !box && n == 4u && (b.paint & 0x08000000u) != 0u && b.axes.w < 10.;
    float ridge = gable ? min(3., b.axes.w * .42) : 0.;
    float eave = b.center.y - ridge;
    vec2 xz;
    float y;
    style = uvec3(b.paint, b.seed, 10u);
    if (vertex < 6u * n) {
        uint i = vertex / 6u;
        vec2 a = corner(b, i, box), c = corner(b, (i + 1u) % n, box);
        uint which = wallCorners[vertex % 6u];
        xz = (which & 1u) == 0u ? a : c;
        y = which >= 2u ? eave : b.base;
        vec2 edge = c - a;
        float width = max(.001, length(edge));
        normal = vec3(edge.y, 0., -edge.x) / width;
        uv = vec3((which & 1u) == 0u ? 0. : width, y - b.floorY, eave - b.floorY);
    } else {
        uint k = vertex - 6u * n;
        style.z = 11u;
        normal = vec3(0., 1., 0.);
        y = eave;
        if (gable) {
            vec2 a = points[b.mesh.x], c = points[b.mesh.x + 1u], d = points[b.mesh.x + 2u];
            uint turn = length(a - c) < length(c - d) ? 1u : 0u;
            uint j = gables[k];
            if (j < 4u)
                xz = points[b.mesh.x + (j + turn) % 4u];
            else {
                uint side = j - 4u;
                xz =
                    .5 * (points[b.mesh.x + (turn + side) % 4u] + points[b.mesh.x + (turn + 3u - side) % 4u]);
                y += ridge;
            }
            vec2 axis = normalize(turn == 0u ? c - a : d - c);
            if (k < 12u) {
                normal = normalize(
                    vec3(axis.y * .42 * (k < 6u ? 1. : -1.), 1., -axis.x * .42 * (k < 6u ? 1. : -1.)));
                style.z = 12u;
            } else {
                normal = vec3(axis.x, 0., axis.y) * (k < 15u ? -1. : 1.);
                style.z = 13u;
            }
        } else if (k < 3u * (n - 2u)) {
            uint j = k % 3u;
            uint index = box ? roofCorners[k] : indices[b.mesh.z + k - j + (j == 0u ? 0u : 3u - j)];
            xz = corner(b, index, box);
        } else {
            gl_Position = vec4(0., 0., -1., 1.);
            return;
        }
        vec2 d = xz - b.center.xz;
        uv = vec3(dot(d, b.axes.xy), dot(d, vec2(-b.axes.y, b.axes.x)), b.center.y - b.floorY);
    }
    origin = vec3(xz.x, y, xz.y);
    gl_Position = bin >= 16u ? shadowPosition(origin) : projectObject(origin);
}
