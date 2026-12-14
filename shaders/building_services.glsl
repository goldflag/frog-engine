#ifndef FROG_BUILDING_SERVICES
#define FROG_BUILDING_SERVICES

// An open-bottom box takes thirty vertices. On top the UV is a signed
// unit square plus the depth in metres. On the sides it is horizontal
// metres, height in metres and relative height. Upper style bits carry
// the half-width, allowing the shader to lay out vents at actual scale.
const vec2 corners[4] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, 1));
void serviceBox(uint vertex, uint type, vec3 halfSize, float offset, vec2 centre,
                out vec2 point, out float y, out vec3 n, out uint detail) {
    uint side = vertex / 6u;
    vec2 plane;
    float h, width = halfSize.x;
    if (side < 4u) {
        uint j = wallCorners[vertex % 6u];
        vec2 a = corners[side], c = corners[(side + 1u) % 4u];
        plane = (j & 1u) == 0u ? a : c;
        h = j < 2u ? 0. : 1.;
        n = vec3(c.y - a.y, 0., a.x - c.x) * .5;
        width = (side & 1u) == 0u ? halfSize.x : halfSize.z;
        uv = vec3((j & 1u) == 0u ? -width : width, h * 2. * halfSize.y, h);
    } else {
        plane = corners[roofCorners[vertex - 24u]];
        n = vec3(0., 1., 0.);
        h = 1.;
        uv = vec3(plane, halfSize.z);
    }
    if (type == 3u) plane *= mix(1., .81, h);
    point = centre + plane * halfSize.xz;
    y = offset + h * 2. * halfSize.y;
    detail = type | (uint(clamp(round(width * 16.), 1., 255.)) << 4u);
}

// The cistern has eight closed sectors (96 vertices), and a steel
// support frame of four upright members, four braces and a platform.
void waterTower(uint vertex, float r, out vec2 point, out float y, out vec3 n, out uint type) {
    float tank = clamp(r * .22, 1.28, 1.96);
    float plinth = min(1.4, r * .23);
    vec2 centre = r * vec2(-.18, .091);
    if (vertex < 96u) {
        uint side = vertex / 12u, k = vertex % 12u;
        bool wall = k < 6u, bottom = k >= 9u;
        bool apex = k == 7u || k == 10u;
        uint j = wall ? wallCorners[k] : uint(k == 8u || k == 11u);
        float theta = float(side + (j & 1u)) * .78539816;
        vec2 direction = vec2(cos(theta), sin(theta));
        float h = !bottom && (!wall || j >= 2u) ? 1. : 0.;
        y = plinth + (h * 1.64 + (k == 7u ? .47 : 0.)) * tank;
        point = centre + (apex ? vec2(0.) : direction * tank);
        float axis = (float(side) + .5) * .78539816;
        n = bottom ? vec3(0., -1., 0.) : normalize(vec3(cos(axis), wall ? 0. : 1.97, sin(axis)));
        uv = vec3(float(side + (j & 1u)), h, apex ? 1. : 0.);
        type = wall ? 4u : bottom ? 6u : 5u;
    } else {
        uint piece = (vertex - 96u) / 6u;
        float radius = .59 * tank;
        if (piece == 8u) {
            point = centre + corners[roofCorners[vertex - 144u]] * (radius + .127);
            n = vec3(0., -1., 0.);
            y = plinth - .041;
        } else {
            uint j = wallCorners[vertex % 6u];
            vec2 a = corners[piece & 3u], b = corners[(piece + 1u) & 3u];
            vec2 t = .5 * (b - a);
            float h = j < 2u ? 0. : 1.;
            float width = piece < 4u ? .085 : .044;
            float d = piece < 4u ? 0. : h;
            point = centre + mix(a, b, d) * radius + t * ((j & 1u) == 0u ? -width : width);
            n = vec3(t.y, 0., -t.x);
            y = h * plinth;
        }
        uv = vec3(0.);
        type = 6u;
    }
}

// Each satellite takes a disjoint range of the original footprint ears.
// A triangle's incircle is wholly inside the roof footprint, including
// next to a court. Only complete groups of three boxes occupy the extra
// draw budget. Match the CPU's plantGroups and plantVertices.
vec3 satelliteSite(Building b, uint group, bool heritage) {
    float r = b.roof.z;
    uint count = b.mesh.y < 14u ? 1u : b.mesh.y < 26u ? 2u : 3u;
    if (group >= count) return vec3(0.);
    if (heritage && group == 0u && r > 3.1) {
        float side = (b.seed & 64u) == 0u ? 1. : -1.;
        vec2 uv = vec2((b.seed & 8u) == 0u ? .23 : -.23, .57 * side);
        mat2 axis = mat2(b.axes.xy, vec2(-b.axes.y, b.axes.x));
        return vec3(b.roof.xy + axis * (uv * r), .37 * r);
    }
    uint total = b.mesh.y - 2u;
    uint first = total * group / count;
    uint size = total * (group + 1u) / count - first;
    vec3 best = vec3(0.);
    uint tests = min(size, 4u);
    for (uint i = 0u; i < tests; ++i) {
        uint face = b.mesh.z + 3u * ((first + i * size / tests + b.seed % total) % total);
        vec2 a = points[b.mesh.x + indices[face]];
        vec2 c = points[b.mesh.x + indices[face + 1u]];
        vec2 d = points[b.mesh.x + indices[face + 2u]];
        vec3 lengthM = vec3(length(c - d), length(d - a), length(a - c));
        float inverse = 1. / max(.001, lengthM.x + lengthM.y + lengthM.z);
        vec2 p = (a * lengthM.x + c * lengthM.y + d * lengthM.z) * inverse;
        float clearance = ((c.x - a.x) * (d.y - a.y) - (c.y - a.y) * (d.x - a.x)) * inverse;
        clearance = min(clearance, distance(p, b.roof.xy) - r);
        if (clearance > best.z) best = vec3(p, clearance);
    }
    return best;
}

// Bin 15 has 150 vertices. Keep every piece within the disc certified
// by the decoder. Large wings can carry smaller outlying groups in the
// unused vertices of the building draw, with no new buffer or draw call.
void mechanical(Building b, uint vertex, uint code, bool depthPass, vec2 shift, float scale, bool extra) {
    uint id = vertex / 30u;
    bool upper = b.roof.z < 0.;
    float r = abs(b.roof.z);
    float variety = float((b.seed >> 7u) & 255u) / 255.;
    uint region = districtOf(code);
    bool heritage = (b.paint & 0x30000000u) != 0u || coverOf(code) == clayRoof;
    float above = b.center.y - b.floorY;
    bool tank = region == yorkCity && r > 5. && above > 14. && above < 115. &&
                finishOf(code) != glassWall && (b.seed % 10u < 4u);
    mat2 axes = mat2(b.axes.xy, vec2(-b.axes.y, b.axes.x));
    uint kind = 14u;
    uint detail = 0u;
    vec3 n;
    vec2 point;
    float y;
    vec2 anchor = upper ? b.center.xz : b.roof.xy;
    uint survey = surveyWall(code);
    if (upper && r >= 3. && above > 108. && (survey == 3u || survey == 7u || (b.seed & 8u) != 0u)) {
        // A screened plenum, two fan housings and narrow aerial supports.
        // The corner of every piece is inside the certified disc.
        vec2 center = vec2(0.);
        float h = clamp(.47 * r, 1.68, 3.21);
        float offset = 0.;
        vec3 size = vec3(.501 * r, .5 * h, .627 * r);
        uint type = 12u;
        if (id == 1u || id == 2u) {
            float fan = min(1.51, .218 * r);
            size = vec3(fan, .26, fan);
            center.y = (id == 1u ? -.25 : .25) * r;
            offset = h;
            type = 8u;
            kind = 15u;
        } else if (id >= 3u) {
            size = vec3(.068, id == 3u ? 2.73 : 1.87, .068);
            center = vec2(.564, .623) * r * (id == 3u ? 1. : -1.);
            type = 5u;
        }
        serviceBox(vertex % 30u, type, size, offset, center, point, y, n, detail);
    } else if (!extra && tank) {
        waterTower(vertex, r, point, y, n, detail);
    } else {
        if (extra) {
            uint group = vertex / 90u;
            id %= 3u;
            vec3 site = satelliteSite(b, group, heritage);
            if (site.z < (heritage ? .76 : 1.32)) {
                gl_Position = vec4(0., 0., -1., 1.);
                return;
            }
            anchor = site.xy;
            r = min(7., site.z);
            variety = fract(variety + .319 * float(group + 1u));
        }
        uint type = 0u;
        vec3 halfSize;
        vec2 center;
        float offset = 0.;
        bool residence = frame.site.w == 1. && region == bayCity && b.roof.w > 0.;
        if (residence) {
            // The same five boxes fit a small brick flue, cap, two
            // vent pots and a raised light over the interior stairs.
            float h = .47 + .55 * variety;
            float w = min(.167 * r, .42);
            float side = (b.seed & 32u) != 0u ? 1. : -1.;
            center = vec2(.144, side * .618) * r;
            if (id == 0u) {
                halfSize = vec3(w, .5 * h, .166);
                type = 10u;
            } else if (id == 1u) {
                halfSize = vec3(w + .043, .064, .206);
                offset = h;
                type = 2u;
            } else if (id < 4u) {
                center.x += (id == 2u ? -.54 : .54) * w;
                halfSize = vec3(.105, .114, .105);
                offset = h + .128;
                type = 3u;
            } else {
                center = vec2(-.21, -.22 * side) * r;
                halfSize = vec3(min(.428 * r, 1.23), .127, min(.224 * r, .712));
                type = 11u;
            }
        } else if (heritage) {
            float signX = (b.seed & 8u) == 0u ? -1. : 1.;
            float signZ = (b.seed & 64u) == 0u ? -1. : 1.;
            center = extra ? vec2(0.) : vec2(.14 * signX, .39 * signZ) * r;
            float w = min(r * (extra ? .74 : .48), (extra ? .647 : .934) + .87 * variety);
            float h = .59 + 1.04 * variety;
            float rise = sectionOf(code) == steppedRoof ? 0. : float(code >> 18u) * .25;
            if (id == 0u) {
                halfSize = vec3(w, (h + rise) * .5, .325);
                offset = -rise;
                type = region == britishCity ? 10u : 1u;
            } else if (!extra && id == 1u) {
                halfSize = vec3(w + .069, .078, .392);
                offset = h;
                type = 2u;
            } else {
                center.x += (extra ? float(id) - 1.5 : float(id) - 3.) * w * .682;
                halfSize = vec3(.149, .208 + .114 * fract(variety + float(id) * .67), .149);
                offset = h + (extra ? 0. : .156);
                type = 3u;
            }
        } else {
            // Keep a service walk between the stair/elevator enclosure
            // and its cooling equipment. Whole layouts rotate with the
            // shell, including Japanese banks of packaged condensers.
            if ((b.seed & 16u) != 0u) axes = mat2(axes[1], -axes[0]);
            if ((b.seed & 32u) != 0u) axes = -axes;
            bool row = region == japanCity ? variety > .27 : variety > .67;
            bool duct = !extra && !row && id >= 3u;
            if (id == 0u) {
                float h = clamp(r * (.22 + .13 * variety), .74, 4.76);
                if (above < 16.) h *= .56;
                halfSize = vec3((row ? .23 : .33) * r, .5 * h, (.18 + .156 * variety) * r);
                center = vec2(-.26, row ? 0. : -.117) * r;
                type = r < 4.2 ? 8u : 0u;
            } else if (duct) {
                if (id == 3u) {
                    halfSize = vec3(.54 * r, .037 * r, .061 * r);
                    center = vec2(-.084, .47) * r;
                } else {
                    halfSize = vec3(.061 * r, .034 * r, .207 * r);
                    center = vec2(-.33, .27) * r;
                }
                type = 7u;
            } else {
                bool many = row && !extra;
                float s = min(many ? 1.416 : 1.87, (many ? .136 : .181) * r);
                halfSize = vec3(s, clamp(.41 * s, .19, .78), s);
                center = vec2(row ? .361 : .44, many ? -.531 + .351 * float(id - 1u) :
                              id == 1u ? .17 : -.315) * r;
                kind = 15u;
            }
        }
        serviceBox(vertex % 30u, type, halfSize, offset, center, point, y, n, detail);
    }
    vec2 position = shift + (anchor + axes * point) * vec2(scale, 1.);
    origin = vec3(position.x, b.center.y + y - .029, position.y);
    normal = n;
    normal.xz = axes * n.xz;
    style = uvec3(b.paint, b.seed, describe(kind, code, detail));
    gl_Position = depthPass ? shadowPosition(origin) : projectObject(origin);
}
#endif
