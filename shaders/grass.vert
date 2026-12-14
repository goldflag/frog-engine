#version 450
#extension GL_GOOGLE_include_directive : require
#include "terrain_height.glsl"
#include "grass.glsl"
#include "alpine_snow.glsl"
#include "bay_street_ferry_site.glsl"

layout(set = 0, binding = 2) uniform sampler2D satellite;
layout(set = 0, binding = 5) uniform sampler2D detailPhoto;
layout(set = 0, binding = 14) uniform texture2D bayPhoto;
layout(set = 0, binding = 16) uniform texture2D groundMask;
layout(set = 0, binding = 17) uniform texture2D streets;

layout(location = 0) out vec2 uv;
layout(location = 1) out vec3 relative;
layout(location = 2) flat out vec4 dye;
layout(location = 3) flat out vec4 shape;
layout(location = 4) flat out int part;

const vec2 corners[6] = vec2[](vec2(-1., 0.), vec2(1., 0.), vec2(-1., 1.),
                              vec2(1., 0.), vec2(1., 1.), vec2(-1., 1.));

Habitat habitat(vec2 angle, float dist) {
    if (runwayInfo.x != 0u && onPavement(angle,4.))
        return Habitat(0., 0., 0., 0., vec3(0.));
    vec2 bay = bayPosition(angle);
    if (bayWeight(bay) > .5) {
        vec2 ferry = sfFerryChart(bay);
        if (atlas.geometry.y > 0u && sfFerryCoverage(ferry) > .45) {
            if (sfFerryBed(ferry) > .06)
                return Habitat(.93, 0., .20, .10, vec3(.128, .174, .043));
            return Habitat(0., 0., 0., 0., vec3(0.));
        }
        vec2 st = bay / baySpan + .5;
        vec3 mask = textureLod(sampler2D(groundMask, bayLinear), st, 0.).rgb;
        vec2 road = textureLod(sampler2D(streets, bayLinear), st, 0.).rg * 25.5;
        vec3 photo = textureLod(sampler2D(bayPhoto, bayLinear), st, 0.).rgb;
        return bayGrass(regionalPhoto(angle,dist,0.,photo,16), mask, road.x - 12.8, road.y);
    }
    vec2 mt = mercatorOffset(angle);
    uint slot = frame.site.w == 4. ? vectorPage(mt * 2.) : missingPage;
    float coverage = 0.;
    vec4 land = vec4(0.);
    if (slot != missingPage) {
        land = textureLod(sampler2DArray(vectorMasks, bayLinear), vec3(fract(mt * 2.), float(slot)), 0.);
        coverage = atlas.transform[slot].w;
    }
    vec2 p = chartLocation(angle);
    vec3 photo = vec3(0.);
    float opacity = 1.;
    if (alpsWeight(p) > .5 && land.b < .28) {
        float fine = swissWeight(p, dist);
        if (fine < 1.)
            photo = textureLod(satellite, p / frame.world.x + .5, 0.).rgb;
        if (fine > 0.)
            photo = mix(photo, textureLod(detailPhoto, p / frame.eye.w + .5, 0.).rgb, fine);
    } else if (slot == missingPage && frame.stream.y > 0.) {
        // Never infer plants in cities from the coarse global basemap.
        for (int z = pageMaxZoom; z >= 13; --z) {
            PageSample page;
            if (lookup(mt, z, float(pageMaxZoom), page)) {
                photo = textureLod(pagePhoto, page.uv, 0.).rgb;
                opacity = page.weight;
                break;
            }
        }
    }
    photo = regionalPhoto(angle,dist,0.,photo,14);
    Habitat site = worldGrass(mt, land, coverage, photo, photo.g > 0.);
    site.cover *= opacity;
    return site;
}

void main() {
    gl_Position = vec4(0., 0., 0., 1.);
    // Three overlapping 128-square lattices. Mercator is conformal, so
    // within a few metres the same pitch works in both horizontal axes.
    int tier = gl_InstanceIndex >> 14;
    int fan = gl_VertexIndex / 6;
    int cells = tier == 0 ? 39424 : (tier == 1 ? 16128 : 6656);
    float pitch = frame.globe.x * (6371000. * TAU / 8192.) / float(cells);
    vec2 phase = frame.mercator.zw * float(cells);
    ivec2 local = ivec2(gl_InstanceIndex & 127, (gl_InstanceIndex >> 7) & 127) - 64;
    if (dot(vec2(local), vec2(local)) > 64. * 64.)
        return;
    ivec2 cell = ivec2(floor(phase)) + local;
    ivec2 key = ivec2(frame.mercator.xy) * cells + cell;
    if (key.x < 0)
        key.x += 8192 * cells;
    if (key.x >= 8192 * cells)
        key.x -= 8192 * cells;
    uint seed = uint(key.x) * 73856093u ^ uint(key.y) * 19349663u ^ uint(tier) * 83492791u;
    vec4 rnd = grassRandom(seed + uvec4(0, 1, 2, 3));
    vec2 offset = (vec2(cell) - phase + .035 + .93 * rnd.xy) * pitch;
    float dist = length(offset);
    float reach = min(52., pitch * 62.);
    if (dist > reach || frame.globe.x < .087)
        return;

    // Reject sideways and rear cells before the height fetches. The lowest
    // horizontal forward component of any ray is independent of its depth.
    float spread = frame.upTan.y - abs(frame.forwardTime.y) * frame.upTan.w;
    vec2 side = frame.rightTan.xz;
    float front = dot(offset, vec2(side.y, -side.x));
    if (spread > 0. && abs(dot(offset, side)) * spread > (front + .75) * frame.rightTan.w + .75)
        return;
    vec2 angle = angularDelta(groundNormal(offset));
    Habitat site = habitat(angle, dist);
    if (site.cover <= .001)
        return;
    vec2 tile = fract((vec2(cell) + .035 + .93 * rnd.xy) / float(cells));
    float patchiness = grassField(tile, 512u);
    float clump = grassField(tile, 4096u);
    float growth = .52 * patchiness + .48 * clump;
    float snow = frame.stream.w * frame.advection.z;
    float shade = woodland(site);
    float cover = (.56 + .44 * smoothstep(.07, .39, growth)) * site.cover;
    // Patches of litter survive where the low layers receive little light.
    float gaps = (tier == 0 ? .57 : (tier == 1 ? .19 : .063)) * shade;
    cover *= 1. - gaps * (1. - smoothstep(.15, .91, growth));
    cover *= 1. - .96 * smoothstep(.10, .81, snow);
    if (rnd.z > cover)
        return;

    vec2 slope;
    float h = rootHeight(offset, slope);
    float agl = abs(frame.eye.y - h);
    if (h < .55 || length(slope) > .95 || agl > 62.)
        return;
    vec4 centre = frame.viewProj * vec4(offset.x, h - frame.eye.y, offset.y, 1.);
    if (any(greaterThan(abs(centre.xy), centre.ww + .87 / vec2(frame.rightTan.w, frame.upTan.w) + .87)))
        return;

    // Winter pasture can stay buried on a clear day. Use the same
    // altitude and aspect as the underlying snow cover.
    if (h > 840. && frame.season.y > 0.) {
        vec3 normal = normalize(vec3(-slope.x, 1., -slope.y));
        float settled = seasonalSnow(h, normal, vec3(0., 1., 0.), 0.);
        if (rnd.z > cover * (1. - smoothstep(.05, .72, settled)))
            return;
        snow = max(snow, settled);
    }
    float wet = frame.stream.w * frame.wind.z;
    float fade = (1. - smoothstep(.62 * reach, reach, dist)) * (1. - smoothstep(31., 62., agl));
    float strength = fade * (1. - smoothstep(.68, .95, length(slope))) * (1. - .73 * snow);
    vec3 cycle = meadowStage(h);
    float wild = site.wild;
    float dry = clamp(.14 + .52 * site.dry + .67 * (.5 - patchiness) + .38 * (rnd.w - .5), 0., 1.);
    dry = mix(dry, .71 + .21 * rnd.w, cycle.x * (.61 + .30 * wild));
    float height = mix(.083, .192, wild) * (.65 + .77 * growth) * (.68 + rnd.w * .69) * strength;
    height *= (1. - .27 * shade) * (1. - .48 * cycle.x);
    if (height < .009)
        return;

    vec4 genes = grassRandom(seed + uvec4(4, 5, 6, 7));
    vec4 leaf = grassRandom(seed + 8u + uint(fan) * 4u + uvec4(0, 1, 2, 3));
    float flowers = smoothstep(.62, .91, grassField(tile, 2048u)) * (.042 + .19 * wild);
    flowers *= (1. + 1.4 * cycle.z) * (1. - smoothstep(.05, .41, cycle.x + cycle.y));
    float weed = .008 + .074 * site.wood + .025 * wild;
    float stalk = (.018 + .117 * dry + .042 * wild) * (1. - .70 * shade);
    float ferns = (tier == 2 ? .72 : (tier == 1 ? .135 : 0.)) * shade;
    ferns *= smoothstep(.28, .61, growth) * (1. - smoothstep(.10, .35, snow));
    // Fallen blades and lobed leaves settle in overlapping pockets.
    // The near grid supplies their geometry from the same draw budget.
    float litter = cycle.y * (.017 + .25 * site.wood) * smoothstep(.12, .65, .61 * clump + .39 * patchiness);
    part = blades;
    if (snow > .41)
        part = fan == 0 ? seedHead : blades;
    else if (tier == 0 && snow < .12 && genes.w < litter)
        part = fallenLeaf;
    // A few clumps of young growth share the outer fern lattice.
    // The habitat masks already exclude paths, masonry and open lawn.
    else if (tier == 2 && genes.x < .24 * shade * smoothstep(.35, .71, growth) * (1. - .79 * cycle.x))
        part = seedling;
    else if (genes.x > 1. - ferns)
        part = frond;
    else if (genes.x < flowers && snow < .13)
        part = fan == 0 ? flowerStem : bloom;
    else if (genes.x >= flowers && genes.x < flowers + weed)
        part = rosette;
    else if (genes.x >= flowers + weed && genes.x < flowers + weed + stalk && fan > 0)
        part = seedHead;

    // All planes and their normals belong to the plant. Turning the camera
    // cannot make a leaf spin. The seed stalk and its flower share a tip.
    bool flower = part == flowerStem || part == bloom;
    float azimuth = genes.y * TAU + (flower ? 0. : 2.0944 * float(fan) + .72 * (leaf.x - .5));
    vec2 outwards = vec2(cos(azimuth), sin(azimuth));
    vec2 across = vec2(-outwards.y, outwards.x);
    float t = frame.wind.w;
    float gust = sin(TAU * dot(tile, vec2(276., 143.)) - dot(frame.wind.xy * t + frame.advection.xy, vec2(.31, .16)));
    float flutter = sin(4.7 * t + genes.z * TAU + gust);
    vec2 wind = frame.wind.xy * (.017 + .009 * gust + .004 * flutter);
    float fall = clamp(.51 * dot(wind, wind) + .088 * wet, 0., .32);
    vec2 q = corners[gl_VertexIndex % 6];
    uv = vec2(q.x, q.y);
    // Keep individual fans short at the outer levels: a very wide
    // silhouette would read as a single row from low grazing angles.
    float width = min(.208, .057 + .41 * pitch) * (.90 + .19 * leaf.x) * (1. - .71 * snow);
    if (tier == 0)
        width *= mix(.93, .54 + .41 * leaf.x, shade);
    float count = round(width * (185. + 63. * leaf.y));
    float tall = height * (.69 + .42 * leaf.y);
    vec2 origin = outwards * (.16 + .22 * (flower ? genes.w : leaf.x)) * min(pitch, .42);
    vec2 reachXZ = (wind + outwards * (.13 + .43 * leaf.z)) * tall;
    float splay = .012 + .039 * shade * leaf.x;
    vec2 stepXZ = reachXZ * q.y + across * (q.x * (width + splay * q.y));
    float rise = tall * q.y * (1. - fall);

    vec3 pigment = mix(vec3(.172, .251, .083), vec3(.086, .138, .066), site.wood);
    pigment = mix(pigment, vec3(.252, .186, .071), dry * dry);
    pigment *= (.92 + .20 * leaf.z + .24 * (clump - .5)) * (1. - .22 * shade);
    if (part == fallenLeaf) {
        float halfLength = (.036 + .041 * leaf.z) * strength;
        float halfWidth = halfLength * (.47 + .52 * leaf.w);
        origin = outwards * (.027 + .076 * leaf.x);
        uv.y = q.y * 2. - 1.;
        stepXZ = across * q.x * halfWidth + outwards * uv.y * halfLength;
        // Lift the tip slightly, keeping the petiole on the soil.
        rise = .009 + q.y * halfLength * (.041 + .12 * leaf.x);
        pigment = mix(vec3(.168, .063, .025), vec3(.414, .254, .073), leaf.y);
        pigment *= 1. - .32 * cycle.x;
    } else if (part == seedling) {
        // A pair of crossing, woody shoots rooted in the same hollow.
        tall = (.46 + .79 * genes.z) * (.78 + .36 * leaf.y) * strength;
        tall *= 1. - .41 * cycle.x;
        origin = outwards * .026;
        rise = tall * q.y * (1. - .68 * fall);
        stepXZ = (outwards * (.18 + .36 * leaf.x) + .27 * wind) * tall * q.y;
        stepXZ += across * q.x * tall * (.33 + .15 * leaf.z);
        pigment = mix(vec3(.047, .085, .037), vec3(.119, .157, .053), leaf.x);
        pigment = mix(pigment, vec3(.213, .137, .048), cycle.x * .64 + cycle.y * .31);
    } else if (part == frond) {
        // Oblique fronds emerge together from a short rhizome.
        tall = (.29 + .33 * genes.z) * (.75 + .41 * leaf.w) * strength;
        tall *= 1. - .45 * cycle.x;
        origin = outwards * .017;
        rise = tall * q.y * (.43 + .44 * leaf.y) * (1. - fall);
        stepXZ = (outwards * (.91 - .36 * leaf.y) + .57 * wind) * tall * q.y;
        stepXZ += across * q.x * tall * (.23 + .12 * leaf.z);
        pigment = mix(vec3(.037, .082, .023), vec3(.113, .164, .038), leaf.x);
        float dryTip = smoothstep(.84, .99, genes.w + .58 * cycle.x + .42 * cycle.y);
        pigment = mix(pigment, vec3(.21, .126, .035), dryTip);
    } else if (part == rosette) {
        stepXZ = (outwards * (.68 + .51 * leaf.x) + .48 * wind) * tall * q.y;
        stepXZ += across * q.x * min(.028, .129 * tall);
        rise *= .36 + .53 * leaf.w;
        pigment *= vec3(.70, .84, 1.07);
    } else if (part == seedHead) {
        rise *= 1.23 + .61 * leaf.w;
        stepXZ = (wind + outwards * (.06 + .27 * leaf.z)) * rise + across * (.012 * q.x);
        pigment = mix(pigment, vec3(.347, .256, .113), .48 + .39 * leaf.y);
    } else if (flower) {
        float y = part == bloom ? 1. : q.y;
        tall = height * (1.22 + .41 * genes.z);
        rise = tall * y * (1. - fall);
        stepXZ = (wind + .22 * outwards) * tall * y;
        if (part == flowerStem) {
            stepXZ += across * (.019 * q.x);
        } else {
            float radius = .010 + .012 * genes.w;
            float incline = .21 + .57 * genes.z;
            uv.y = q.y * 2. - 1.;
            stepXZ += radius * (q.x * across + uv.y * outwards * sqrt(1. - incline * incline));
            rise += radius * uv.y * incline;
            pigment = patchiness > .64 ? vec3(.82, .53, .057) : vec3(.81, .78, .65);
            if (wild > .55 && patchiness < .36)
                pigment = vec3(.35, .21, .55);
        }
    }
    // Let the far tufts pick up the actual survey colour as they merge
    // into the turf. Blade count and origin remain fixed during approach.
    float distant = smoothstep(4., 19., dist);
    vec3 floorColor = meadowPigment(site.albedo, cycle, site.wood);
    pigment = mix(pigment, floorColor, (part == seedling ? .23 : .83) * distant);
    vec2 horizontal = origin + stepXZ;
    float rootSlope = dot(slope, origin + across * (part == blades ? q.x * width : 0.));
    if (part == fallenLeaf)
        rootSlope = dot(slope, horizontal);
    float y = h + rootSlope + rise - .007;
    vec3 n = groundNormal(offset);
    float dip = dot(offset, offset) * frame.world.y / (1. + n.y);
    relative = vec3(offset.x + horizontal.x, y - frame.eye.y - dip, offset.y + horizontal.y);
    relative.xz += h * n.xz;
    dye = vec4(pigment, leaf.w);
    shape = vec4(slope, azimuth, count);
    gl_Position = frame.viewProj * vec4(relative, 1.);
}
