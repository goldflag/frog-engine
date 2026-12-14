#version 450
#extension GL_GOOGLE_include_directive : require
#include "district.glsl"
#include "architecture.glsl"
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

#include "building_services.glsl"
#include "house_trim.glsl"

// Keep a grouped shaft within one bay of the podium's centre line.
uint shaftPhase(Building b, vec2 a, vec2 c, float width) {
    vec2 datum = b.roof.z < 0. ? b.roof.xy : b.center.xz;
    float along = dot(.5 * (a + c) - datum, (c - a) / width);
    return uint(clamp(round(along * 4.) + 32., 0., 63.));
}

// Four projecting stone piers separate the central triplet and outer
// pairs. The same geometry reaches the depth and reflection passes.
void pilaster(Building b, uint vertex, uint code, bool depthPass, vec2 shift, float scale) {
    uint post = vertex / 30u, edge = post / 4u;
    if (edge >= b.mesh.y) {
        gl_Position = vec4(0., 0., -1., 1.);
        return;
    }
    vec2 a = corner(b, edge, false), c = corner(b, (edge + 1u) % b.mesh.y, false);
    float width = max(.001, length(c - a));
    vec2 axis = (c - a) / width;
    float pitch = shaftPitch(b.seed);
    float centre = .5 * width - shaftShift(shaftPhase(b, a, c, width), width, pitch);
    float x = centre + pitch * ((post & 2u) == 0u ? -1. : 1.) * ((post & 1u) == 0u ? 1.83 : 4.49);
    if (min(x, width - x) < .44) {
        gl_Position = vec4(0., 0., -1., 1.);
        return;
    }
    bool crest = b.center.y - b.floorY >= .948 * float(code >> 15u);
    float height = b.center.y - b.base + (crest ? .59 : 0.);
    vec2 point;
    float y;
    uint detail;
    serviceBox(vertex % 30u, 13u, vec3(.303, .5 * height, .165), 0., vec2(x, -.13),
               point, y, normal, detail);
    mat2 basis = mat2(axis, vec2(-axis.y, axis.x));
    vec2 position = shift + (a + basis * point) * vec2(scale, 1.);
    normal.xz = basis * normal.xz;
    origin = vec3(position.x, b.base + y, position.y);
    style = uvec3(b.paint, b.seed, describe(14u, code, detail));
    gl_Position = depthPass ? shadowPosition(origin) : projectObject(origin);
}

// Offset consecutive walls in the footprint's own metre grid. The CPU
// checks all cap and edge triangles at this exact run before selecting a
// sloped or stepped roof. The picker follows the same sections.
vec3 insetCorner(Building b, uint i, float run) {
    uint n = b.mesh.y;
    vec2 p = points[b.mesh.x + i];
    vec2 previous = points[b.mesh.x + (i + n - 1u) % n];
    vec2 next = points[b.mesh.x + (i + 1u) % n];
    float cut = 0.;
    if ((b.paint & 0x40000000u) != 0u) {
        // Only joined contours (at most 80 points) need to skip a
        // courtyard bridge. Match architecture::neighbours exactly.
        for (uint k = 0u; k < n; ++k) {
            if (k == i || points[b.mesh.x + k] != p) continue;
            vec2 left = points[b.mesh.x + (k + n - 1u) % n];
            vec2 right = points[b.mesh.x + (k + 1u) % n];
            if (next == left) {
                next = right;
                cut = 1.;
            }
            if (previous == right) previous = left;
        }
    }
    vec2 u = p - previous;
    vec2 v = next - p;
    float a = max(.001, length(u)), c = max(.001, length(v));
    u /= a;
    v /= c;
    float limit = .46 * min(a, c) / max(.001, abs(u.x*v.y - u.y*v.x));
    float k = min(limit, run / max(.20, 1. + dot(u, v)));
    return vec3(p + k * vec2(-u.y - v.y, u.x + v.x), cut);
}

// Roof material uses the true oriented extents even for very long wings.
// The mirror shader still expects the original RGB. In the colour pass
// use its spare roof pigment for the unit axis, inset and apron flag.
void roofUV(Building b, vec2 p, uint kind, uint code, float run, bool terrace) {
    vec2 d = p - b.center.xz;
    uv = vec3(dot(d, b.axes.xy), dot(d, vec2(-b.axes.y, b.axes.x)), b.axes.z);
    style.z = describe(kind, code, uint(clamp(round(8. * b.axes.w), 0., 4095.)));
    if (!mirrorPass)
        style.x = packSnorm4x8(vec4(b.axes.xy, run * .125, terrace ? 1. : 0.));
}
uint frontage(float metres) {
    return uint(min(4095., round(metres * 8.)));
}

void gableEnd(Building b, vec2 xz, float height, bool window, uint code) {
    vec2 side = vec2(-b.axes.y, b.axes.x);
    uv = vec3(dot(xz - b.center.xz, side), height, b.axes.w);
    style.z = describe(13u, code, window ? 1u : 0u);
}
// Carry signed distance to the long axis in z. Every shared crossing
// uses the same endpoint order so neighbouring ears meet exactly.
vec3 gablePoint(Building b, uint index) {
    vec2 p = points[b.mesh.x + index];
    return vec3(p, dot(p - b.center.xz, vec2(-b.axes.y, b.axes.x)));
}
vec3 ridgePoint(vec3 a, vec3 c) {
    vec3 l = a.z < 0. ? a : c, r = a.z < 0. ? c : a;
    return vec3(mix(l.xy, r.xy, l.z / (l.z - r.z)), 0.);
}
// Keep the surveyed wall ring. Split a triangle touching both pitches
// into a triangle and a quadrilateral, and close the raking end of each
// wall up to the same ridge. The ray picker mirrors both operations.
bool irregularGable(Building b, uint k, uint code, float ridge, out vec2 xz, out float y) {
    uint n = b.mesh.y, face = k / 9u, i = k % 9u;
    if (face < n) {
        vec3 a = gablePoint(b, face), c = gablePoint(b, (face + 1u) % n);
        bool cut = (a.z < 0.) != (c.z < 0.);
        vec3 top = cut ? ridgePoint(a, c) : c;
        const uint wedge[9] = uint[](0u,1u,2u, 0u,2u,4u, 4u,2u,3u);
        uint j = wedge[i];
        vec3 p = j < 2u ? a : j == 2u ? top : c;
        xz = p.xy;
        float height = (j == 0u || j == 4u) ? 0. : ridge * max(0., 1. - abs(p.z) / b.axes.w);
        y = b.center.y - ridge + height;
        vec2 edge = normalize(c.xy - a.xy);
        normal = vec3(edge.y, 0., -edge.x);
        gableEnd(b, xz, height, cut && min(abs(a.z), abs(c.z)) > .97, code);
        return true;
    }
    if (face >= 2u * n - 2u) return false;
    uint first = b.mesh.z + (face - n) * 3u;
    vec3 a = gablePoint(b, indices[first]);
    vec3 c = gablePoint(b, indices[first + 1u]);
    vec3 d = gablePoint(b, indices[first + 2u]);
    bool sa = a.z < 0., sc = c.z < 0., sd = d.z < 0.;
    bool left = sa;
    vec3 p;
    if (sa == sc && sc == sd) {
        if (i >= 3u) return false;
        p = i == 0u ? a : i == 1u ? c : d;
    } else {
        // Rotate the lone vertex across the ridge into a.
        if (sa == sc) { vec3 t = a; a = d; d = t; }
        else if (sa == sd) { vec3 t = a; a = c; c = t; }
        left = i < 3u ? a.z < 0. : c.z < 0.;
        vec3 u = ridgePoint(a, c), v = ridgePoint(a, d);
        p = i == 0u ? a : (i == 1u || i == 3u) ? u : (i == 4u || i == 7u) ? c : i == 8u ? d : v;
    }
    xz = p.xy;
    y = b.center.y - ridge * min(1., abs(p.z) / b.axes.w);
    float slope = ridge / b.axes.w * (left ? -1. : 1.);
    normal = normalize(vec3(-b.axes.y * slope, 1., b.axes.x * slope));
    roofUV(b, xz, 12u, code, 0., false);
    return true;
}

// The baked San Francisco chart already carries the painted timber and
// stucco colours, roof flags and heights of its own building survey.
uint bayStyle(Building b) {
    if (b.roof.w > 0.)
        return uint(b.roof.w);
    bool home = (b.paint & 0x01000000u) != 0u;
    bool pitched = (b.paint & 0x08000000u) != 0u;
    uint finish = home ? ((b.seed & 512u) != 0u ? sidingWall : renderWall) : concreteWall;
    if ((b.paint & 0x04000000u) != 0u) finish = glassWall;
    uint cover = pitched ? ((b.seed & 3u) != 0u ? slateRoof : clayRoof) :
                           ((b.seed & 24u) != 0u ? gravelRoof : paleRoof);
    return bayCity | (finish << 4u) | (cover << 7u);
}

void main() {
    uint vertex = uint(gl_VertexIndex) & 16383u;
    uint bin = uint(gl_VertexIndex) >> 14;
    bool box = (bin & 15u) == 0u;
    bool paged = frame.site.w == 4.;
    uint slot = buildingPage(item.x);
    Building b = buildings[item.x + (paged ? atlas.offsets.x : 0u)];
    vec2 shift = vec2(0.);
    float scale = 1.;
    if (paged) {
        b.mesh.x += atlas.offsets.y + slot * cityPoints;
        b.mesh.z += atlas.offsets.z + slot * cityIndices;
        float datum = uintBitsToFloat(item.y);
        b.center.y += datum;
        b.base += datum;
        b.floorY += datum;
        shift = atlas.transform[slot].xy;
        scale = atlas.transform[slot].z;
    }
    uint code = paged ? uint(b.roof.w) : bayStyle(b);
    if ((bin & 15u) == 15u) {
        if (paged && (b.paint&0x08000000u)!=0u && (code>>18u)!=0u)
            houseTrim(b,vertex,code,bin>=16u,shift,scale);
        else
            mechanical(b, vertex, code, bin >= 16u, shift, scale, false);
        return;
    }
    uint n = box ? 4u : b.mesh.y;
    bool gable = !box && (b.paint & 0x08000000u) != 0u &&
                 ((n == 4u && b.axes.w < 10.) || (n > 4u && (paged || b.roof.w > 0.)));
    uint section = box ? 0u : sectionOf(code);
    float run = section == 0u ? 0. : float((code >> 12u) & 63u) * .125;
    float rise = float(code >> 18u);
    float ridge = gable ? (rise > 0. ? .125 * rise : min(3., b.axes.w * .42)) : section == 0u ? 0. : rise * .25;
    float eave = b.center.y - ridge;
    vec2 xz;
    float y;
    style.xy = uvec2(b.paint, b.seed);
    uint strips = min(section, 2u);
    uint strip = vertex / (6u * n);
    if (strip <= strips) {
        uint i = vertex / 6u - strip * n, j = (i + 1u) % n;
        uint which = wallCorners[vertex % 6u];
        bool start = (which & 1u) == 0u, upper = which >= 2u;
        vec2 a = corner(b, i, box), c = corner(b, j, box);
        vec2 l = a, r = c;
        float startY = eave, endY = b.center.y;
        if (strip > 0u) {
            vec3 inner = insetCorner(b, i, run);
            if (inner.z > .5) {
                gl_Position = vec4(0., 0., -1., 1.);
                return;
            }
            l = inner.xy;
            r = insetCorner(b, j, run).xy;
            if (section == mansardRoof) {
                float knee = clamp(1.06 / run, .16, .46);
                float height = eave + .71 * ridge;
                if (strip == 1u) {
                    l = mix(a, l, knee);
                    r = mix(c, r, knee);
                    endY = height;
                } else {
                    a = mix(a, l, knee);
                    c = mix(c, r, knee);
                    startY = height;
                }
            } else if (strip == 2u) {
                a = l;
                c = r;
            }
        }
        vec2 edge = c - a;
        float width = max(.001, length(edge));
        normal = vec3(edge.y, 0., -edge.x) / width;
        xz = start ? a : c;
        if (strip == 1u || (strip == 2u && section == mansardRoof)) {
            if (upper) xz = start ? l : r;
            if (section != steppedRoof) {
                y = upper ? endY : startY;
                float rise = endY - startY;
                // Vary the normal over a return whose two mitres differ.
                vec2 inward = vertex % 6u < 3u ? l - a : r - c;
                vec2 along = vertex % 6u < 3u ? edge : r - l;
                normal = normalize(cross(vec3(inward.x, rise, inward.y), vec3(along.x, 0., along.y)));
                uv = vec3(dot(xz - a, edge) / width, y - startY, rise);
                if (!mirrorPass)
                    style.x = packSnorm4x8(vec4(edge / width, run * .125, strip == 2u ? -1. : 0.));
                style.z = describe(12u, code, frontage(width));
            } else {
                y = eave;
                normal = vec3(0., 1., 0.);
                roofUV(b, xz, 11u, code, 0., true);
            }
        } else {
            float top = strip == 0u ? eave : b.center.y;
            y = upper ? top : strip == 0u ? b.base : eave;
            uv = vec3(start ? 0. : width, y - b.floorY, top - b.floorY);
            // Survey terraces share one storey grid. Roof finish bits in
            // this wall-only varying carry the construction period instead.
            uint age = surveyWall(code);
            if (age == 7u) age = 3u;
            uint wall = (code & 127u) | (age << 7u);
            if (age != 0u) uv.z = float(code >> 15u);
            if (age == 3u) {
                // Keep a grouped shaft near the podium's centre line
                // through the setbacks. The two shape bits and four
                // otherwise unused flags hold a quarter-metre offset.
                uint phase = shaftPhase(b, a, c, width);
                wall |= (phase & 3u) << 10u;
                style.x = (style.x & 0x0fffffffu) | ((phase >> 2u) << 28u);
            }
            style.z = describe(10u, wall, frontage(width));
        }
    } else {
        uint k = vertex - 6u * n * (strips + 1u);
        normal = vec3(0., 1., 0.);
        y = b.center.y;
        if (gable && n > 4u) {
            if (!irregularGable(b, k, code, ridge, xz, y)) {
                gl_Position = vec4(0., 0., -1., 1.);
                return;
            }
        } else if (gable && k < 18u) {
            vec2 a = points[b.mesh.x], c = points[b.mesh.x + 1u], d = points[b.mesh.x + 2u];
            // The ridge of an attached terrace runs along the street
            // even when the party wall is much longer than its frontage.
            bool turnAxis = rise > 0. ? abs(dot(a-c,b.axes.xy)) < abs(dot(c-d,b.axes.xy)) :
                                        length(a-c) < length(c-d);
            uint turn = turnAxis ? 1u : 0u;
            float hip = float((code >> 12u) & 63u) / 128.;
            uint j = gables[k];
            if (j < 4u) {
                xz = points[b.mesh.x + (j + turn) % 4u];
                y = eave;
            } else {
                uint side = j - 4u;
                vec2 left = .5 * (points[b.mesh.x + turn] + points[b.mesh.x + (turn + 3u) % 4u]);
                vec2 right = .5 * (points[b.mesh.x + turn + 1u] + points[b.mesh.x + turn + 2u]);
                xz = mix(left,right,side==0u ? hip : 1.-hip);
            }
            vec2 axis = normalize(turn == 0u ? c - a : d - c);
            if (k < 12u || hip > 0.) {
                if (k < 12u) {
                    float slope = ridge / max(.01, b.axes.w) * (k < 6u ? 1. : -1.);
                    normal = normalize(vec3(axis.y * slope, 1., -axis.x * slope));
                } else {
                    float slope = ridge / max(.01,2. * hip * b.axes.z) * (k < 15u ? -1. : 1.);
                    normal = normalize(vec3(axis.x*slope,1.,axis.y*slope));
                }
                roofUV(b, xz, 12u, code, 0., false);
                if (!mirrorPass && hip > 0.)
                    style.x = packSnorm4x8(vec4(b.axes.xy, -2.*hip, k < 12u ? 0. : -1.));
            } else {
                normal = vec3(axis.x, 0., axis.y) * (k < 15u ? -1. : 1.);
                gableEnd(b, xz, y - eave, true, code);
            }
        } else if (k < 3u * (n - 2u)) {
            uint j = k % 3u;
            uint index = box ? roofCorners[k] : indices[b.mesh.z + k - j + (j == 0u ? 0u : 3u - j)];
            xz = section != 0u ? insetCorner(b, index, run).xy : corner(b, index, box);
            roofUV(b, xz, 11u, code, box ? 0. : run, false);
        } else if (paged && !box && surveyWall(code) == 7u) {
            pilaster(b, k - 3u * (n - 2u), code, bin >= 16u, shift, scale);
            return;
        } else if (paged && !box && (b.paint & 0x80000000u) != 0u) {
            mechanical(b, k - 3u * (n - 2u), code, bin >= 16u, shift, scale, true);
            return;
        } else {
            gl_Position = vec4(0., 0., -1., 1.);
            return;
        }
    }
    xz = shift + xz * vec2(scale, 1.);
    origin = vec3(xz.x, y, xz.y);
    gl_Position = bin >= 16u ? shadowPosition(origin) : projectObject(origin);
}
