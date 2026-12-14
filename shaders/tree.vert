#version 450
#extension GL_GOOGLE_include_directive : require
#include "district.glsl"
#include "phenology.glsl"

// The depth draw only emits the six vertices of the silhouette.
// Specialization removes the full branching path from every caster.
layout(constant_id = 0) const bool shadow = false;
layout(location = 0) in uvec2 item;
layout(location = 0) out vec3 point;
layout(location = 1) out vec2 uv;
layout(location = 2) flat out uvec2 tile;
layout(location = 3) flat out vec3 right;
layout(location = 4) out vec3 local;
layout(location = 5) flat out float fade;
layout(location = 6) out vec3 cap;
layout(location = 7) out vec2 detailUV;
layout(location = 8) flat out vec3 along;
layout(location = 9) flat out vec4 growthStage;
layout(location = 10) flat out vec4 envelope;
layout(location = 11) flat out float elevation;
#include "branches.glsl"
#include "palm.glsl"
#include "ficus.glsl"

const vec2 corners[6] =
    vec2[](vec2(-1., 0.), vec2(1., 0.), vec2(-1., 1.), vec2(1., 0.), vec2(1., 1.), vec2(-1., 1.));

void main() {
    uint vertex = uint(gl_VertexIndex) & 16383u;
    uint index = shadow ? 0u : vertex / 6u;
    uvec2 tree = crowns[item.x];
    vec2 center = crownXZ(tree.x, item.x);
    bool urban = frame.site.w == 4. && item.x >= atlas.offsets.w;
    bool census = urban && censusPage(item.x);
    bool inferred = urban && !census;
    vec2 placement = inferred ? slopeProfile(item.y) : vec2(uintBitsToFloat(item.y), 1.);
    float ground = placement.x;
    vec3 base = vec3(center.x, ground, center.y);
    uint traits = tree.y;
    float height = crownHeight(traits) * placement.y;
    Growth g = growth(traits, height);
    // VectorTree::curbside reuses the high-pruned street profile. Paged
    // trees keep their random high bits for LOD and streaming fade.
    bool surveyed = census && (traits & 512u) != 0u;
    bool street = surveyed || (item.x >= atlas.geometry.z && item.x < atlas.geometry.w);
    bool shrub = understorey(item.x, traits);
    if (shrub) {
        g.low = .03;
        g.form = (g.seed & 2u) == 0u ? 2u : 5u;
        g.radius = .83 + .103 * float((traits >> 13u) & 7u);
        if (inferred)
            g.radius *= 1. + .29 * tropicalStand(traits, center.y);
    } else if (!street && !urban) {
        forestProfile(g, traits, height);
    } else if (!street) {
        // Both the park survey and the vector generator report spread.
        // Trees on exposed shoulders grow lower and more compact.
        float spread = float((traits >> 13u) & 7u);
        if (inferred) {
            g.low *= mix(.45, 1., placement.y);
            g.radius = min(.82, g.radius * (.89 + .103 * spread) * (1.22 - .22 * placement.y));
            if (!g.pine) {
                // A short tropical return often represents an interlocked
                // group. Let its lower forks overlap the adjacent groups.
                float stand = tropicalStand(traits, center.y);
                if (stand > entropy(g.seed + 557u) && g.form != 4u && g.form != 6u)
                    g.form = (g.seed & 2u) == 0u ? 0u : 5u;
                g.low *= 1. - .49 * stand;
                // A low, continuous coastal canopy seldom resolves into
                // separate maxima. Give each measured group a broader
                // footprint without increasing its sampled height.
                float width = min(1.73, 11.7 / max(4., crownHeight(traits)));
                width *= .89 + .28 * entropy(g.seed + 75u);
                g.radius = mix(g.radius, max(g.radius, width), stand);
            }
        } else {
            g.radius *= .82 + .056 * spread;
        }
    }
    if (street) {
        // The inventory records trunk diameter, while the crown is an
        // estimate. Keep high-pruned trees narrow over the pavement.
        float trunk = float((traits >> (surveyed ? 13u : 24u)) & 63u) * .01;
        g.trunk = clamp(trunk / height, .009, .036);
        g.radius *= g.pine ? .84 : .62;
        g.low = max(g.low, clamp(2.48 / height,.29,.57));
    }
    uint species = street && !surveyed ? traits >> 30u : 0u;
    bool clipped = species == 3u;
    bool isPalm = species == 1u || species == 2u;
    if (clipped) {
        g.form = 3u;
        g.low = .49;
        g.radius = min(.536 + .066 * entropy(g.seed), 4.32 / height);
    }
    float radius = isPalm ? palmRadius(g, height, species == 1u) : height * g.radius;
    // Centre and vertical stretch in units of tree height. The light
    // model works in crown space, with equal radius along all axes.
    float lower = isPalm ? 1. - 1.62 * radius / height : g.low;
    envelope = vec4(.5 * (1. + lower), 2. / (1. - lower), radius / height, g.phase);
    float rank = crownRank(traits);
    vec2 q = corners[vertex % 6u];
    vec3 toEye = -relativePoint(base + up * (.5 * height));
    float distanceM = length(toEye);
    float limit = meshRange(item.x, traits, rank, height);
    float lod = shadow || shrub ? 1. : smoothstep((isPalm ? .82 : .64) * limit, limit, distanceM);
    bool mesh = index >= 17u;
    float reach = shrub ? sprayRange(rank) : crownRange(rank, height);
    fade = mesh ? 1. - lod : -lod;
    if (shrub && !shadow && index == 0u)
        fade *= smoothstep(2.7 * height, 9.6 * height, distanceM);
    if (fade == 0.) {
        gl_Position = vec4(0., 0., 0., 1.);
        return;
    }

    // A grove of established trees tends to share pigments. Sample the
    // local chart, which remains fixed even as the render origin moves.
    vec2 grove = vec2(tree.x & 65535u, tree.x >> 16u);
    float scale = urban ? .0625 : .375;
    grove *= scale;
    float vigor = .50 + .27 * sin(dot(grove, vec2(.024, .013))) + .22 * sin(dot(grove, vec2(.014, -.052)));
    growthStage = fullLeaf;
    if (frame.season.y > 0. && !g.pine && !g.cypress && !g.gum && !isPalm && !clipped) {
        vec3 variety = vec3(entropy(g.seed + 541u), entropy(g.seed + 97u), entropy(g.seed + 329u));
        vec2 delta = (center - frame.site.xy) / vec2(frame.site.z, 6371000.);
        // Some low shrubs keep their leaves through the winter.
        if (!shrub || entropy(g.seed + 211u) > .21)
            growthStage = leafStage(ground, delta, height, urban || street, vigor, variety);
        growthStage.w = g.low;
    }
    tile = uvec2(g.form, (traits & 0xffffff00u) | uint(255. * vigor));
    uv = vec2(q.x * .5 + .5, q.y);
    along = up;
    cap = vec3(0.);
    elevation = 0.;
    detailUV = vec2(0.);
    vec2 axisXY = vec2(cos(g.phase), sin(g.phase));
    vec3 p;
    if (isPalm) {
        vec3 view = shadow ? beamDirection() : toEye / max(.01, distanceM);
        p = palm(g, height, radius, species == 1u, index, q, view);
    } else if (mesh) {
        p = (clipped ? figTree(g, index - 17u, q, height)
                     : grow(g, index - 17u, q, height)) * height;
    } else if (index == 0u) {
        // The last visible crown and the shadow use one silhouette each.
        // Seen from above, the crown has a stationary plan orientation.
        vec3 dir = shadow ? beamDirection() : toEye / max(.01, distanceM);
        vec2 axis = length(dir.xz) < .001 ? vec2(0., 1.) : normalize(dir.xz);
        right = vec3(-axis.y, 0., axis.x);
        radius *= 1. + .071 * smoothstep(.36, .96, distanceM / reach);
        // The baker projects a unit-width, unit-height tree. Transform
        // the viewing angle into that space before choosing the pair of
        // adjacent elevations. Each pixel now covers the same projected
        // area in side, oblique and plan views of this particular crown.
        vec2 tilt = normalize(vec2(max(.0001, length(dir.xz)), max(.0, dir.y) * 2. * radius / height));
        elevation = atan(tilt.y, tilt.x) * (2. / PI);
        vec3 depth = vec3(axis.x, 0., axis.y);
        vec3 lateral = right * (q.x * radius);
        vec3 disk = lateral - depth * ((2. * q.y - 1.) * radius);
        float lowerStem = shrub ? -.30 : -.045;
        float y = mix(lowerStem, 1.012, q.y);
        y = mix(y, q.y, tilt.y);
        vec3 plane = up * (height * tilt.x) - depth * (2. * radius * tilt.y);
        p = lateral + up * (.5 * height) + plane * (y - .5);
        // Keep the root on the same ray as its survey return. Advance
        // the cap along that ray as it turns toward the zenith.
        p += dir * (.26 * height * tilt.y * tilt.y * tilt.y);
        along = normalize(plane);
        vec2 chart = vec2(dot(disk.xz, axisXY), dot(disk.xz, vec2(-axisXY.y, axisXY.x))) / radius;
        cap = vec3(.5 + .5 * chart, smoothstep(.75, 1., elevation));
    } else if (shrub) {
        p = thicket(g, index - 1u, q) * height;
        fade *= 1. - smoothstep(.48 * reach, reach, distanceM);
    } else {
        // Retain the same branching habit at intermediate distances. Roll
        // one spray about its branch axis instead of drawing a solid fork.
        Limb b = primary(g, (index - 1u) * (g.pine ? 4u : 1u));
        vec3 root = b.root * height;
        if (!g.pine && (index & 1u) == 0u)
            root = primary(g, index - 2u).root * height;
        vec3 span = b.tip * height - root;
        vec3 view = toEye + up * (.5 * height) - root;
        vec3 across = cross(span, view);
        float width = length(across);
        right = across / max(.0001, width);
        along = normalize(span);
        // Stripped shoots fall below the pixel budget earlier than
        // full sprays. Keep the scaffold on the far crown and fade
        // these extra tips before they become isolated single pixels.
        float end = mix(min(reach, limit * 4.2), reach, growthStage.x);
        float edge = smoothstep(.16, .44, width / max(.0001, length(view) * length(span)));
        fade *= edge * (1. - smoothstep((.38 + .11 * growthStage.x) * end, end, distanceM));
        float halfWidth = (g.pine ? .24 : .32) * length(span);
        p = root + span * q.y + right * (q.x * halfWidth);
        tile.x = g.pine || g.cypress ? 14u : 12u;
    }
    if (tile.x == 12u || tile.x == 14u) {
        uint spray = index * 0x9e3779b9u + g.seed;
        // A negative plan weight identifies the sixteen larger
        // intermediate boughs that carry terminal shoots up close.
        if (tile.x == 12u && !mesh)
            cap.z = -lod;
        growthStage.w = float((spray ^ g.seed * 0x7feb352du) >> 8u) * (1. / 16777216.);
        cap.xy = vec2((spray >> 12u) & 1u, (spray >> 15u) & 1u);
        if (g.gum)
            cap.xy = vec2(0., 1.);
        else if (tile.x == 12u && !shrub && !street && (spray & 3u) != 0u) {
            // Keep most leaves on one tree in the same botanical family.
            uint blade = g.form == 2u ? 2u : (g.form == 6u ? 1u : (g.form == 5u ? 3u : 0u));
            cap.xy = vec2(blade & 1u, blade >> 1u);
        }
    }
    if (tile.x < barkTile && (((traits >> 20) + index) & 1u) != 0u) {
        uv.x = 1. - uv.x;
        right = -right;
    }
    local = p / vec3(radius, height, radius);
    if (tile.x < 19u)
        detailUV += vec2(rank, entropy(g.seed + 69u));
    if (tile.x < 8u && growthStage.x < 1.) {
        vec3 tangent = spoke(g.phase);
        detailUV = vec2(dot(right, tangent), dot(right, vec3(-tangent.z, 0., tangent.x))) * (.5 / g.radius);
    }
    // Keep every root, branch joint and its shadow in one deformation
    // field. A second, faster wave flexes only the free leaf tips.
    if (!isPalm && !street) {
        // A slightly elongated crown, fixed in the tree's local frame.
        // Apply it to the whole scaffold including its plan and shadow.
        float oval = (.044 + .117 * entropy(g.seed + 863u)) * smoothstep(.08, .44, local.y);
        p.xz += oval * (2. * dot(p.xz, axisXY) * axisXY - p.xz);
    }
    vec2 lean = vec2(entropy(g.seed + 67u), entropy(g.seed + 503u)) - .5;
    p.xz += p.y * lean * (isPalm ? .067 : (g.pine ? .052 : .16));
    if (distanceM < 530.) {
        vec2 wind = frame.wind.xy;
        float time = frame.wind.w;
        vec2 phase = center - (wind * time + frame.advection.xy);
        float gust = sin(dot(phase, vec2(.076, .053)));
        float sway = .68 + .40 * gust + .33 * sin(1.6 * time + rank * TAU);
        float bend = max(0., p.y) * (g.pine ? .0011 : .0017) * sway;
        if (tile.x == 12u || tile.x == 14u) {
            float wave = 4.8 * time + float(index / 2u) * 2.15 + rank * TAU;
            bend += radius * q.y * (mesh ? .00063 : .0012) * sin(wave);
        }
        if (isPalm) {
            bend *= .60;
            if (tile.x >= 19u) {
                float flutter = sin(3.6 * time + cap.y * 19. + rank * TAU);
                bend += radius * uv.y * uv.y * (.0025 * flutter + .0063 * gust);
            }
        }
        // The same wind pushes less hard on a crown without leaves.
        bend *= .53 + .47 * growthStage.x;
        p.xz += wind * bend * (1. - smoothstep(300., 530., distanceM));
    }
    // The leaf-rank channel is free on these two evergreen profiles.
    if (clipped || g.gum)
        growthStage.w = clipped ? -1. : -2.;
    point = base + p;
    gl_Position = shadow ? shadowPosition(point) : projectObject(point);
}
