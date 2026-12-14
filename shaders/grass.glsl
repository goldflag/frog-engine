#ifndef FROG_GRASS
#define FROG_GRASS
#include "city_surface.glsl"
#include "phenology.glsl"

const int blades = 0, rosette = 1, seedHead = 2, flowerStem = 3, bloom = 4, frond = 5, fallenLeaf = 6, seedling = 7;

// Hash the *integer* cell, including the tile. Float world coordinates lose
// several metres of precision near the date line. The two multiplies also
// decorrelate neighbouring blades along a single fan.
vec4 grassRandom(uvec4 x) {
    x = (x ^ (x >> 16u)) * 0x7feb352du;
    x = (x ^ (x >> 15u)) * 0x846ca68bu;
    return vec4((x ^ (x >> 16u)) >> 8u) * (1. / 16777216.);
}

// Land cover is much coarser than one plant. Separate the large changes in
// vigour from the small tussocks. Neighbour samples wrap at z13 tile edges.
float grassField(vec2 tile, uint size) {
    vec2 p = tile * float(size);
    uvec2 cell = uvec2(floor(p));
    uvec2 x = (cell.xx + uvec2(0, 1)) & (size - 1u);
    uvec2 y = (cell.yy + uvec2(0, 1)) & (size - 1u);
    vec4 samples = grassRandom(x.xyxy * 73856093u ^ y.xxyy * 19349663u);
    vec2 f = smoothstep(vec2(0.), vec2(1.), fract(p));
    vec2 a = mix(samples.xz, samples.yw, f.x);
    return mix(a.x, a.y, f.y);
}

struct Habitat {
    float cover;
    float wood;
    float dry;
    float wild;
    vec3 albedo;
};

float greenIndex(vec3 photo) {
    return (photo.g - .5 * (photo.r + photo.b)) / (.012 + photo.r + photo.g + photo.b);
}

// The Bay's green channel records canopy, not lawn. Recover open grass
// from the aerial survey. Leave the sidewalk and driveway edge clear.
Habitat bayGrass(vec3 photo, vec3 mask, float road, float radius) {
    float walk = mix(1.15,4.14,smoothstep(2.4,3.75,radius));
    if (mask.r > .035 || mask.b > .035 || road > -walk)
        return Habitat(0., 0., 0., 0., vec3(0.));
    float green = greenIndex(photo);
    float grass = smoothstep(.049, .15, green) * smoothstep(.002, .026, photo.g - photo.b);
    float wood = smoothstep(.09, .73, mask.g);
    float dry = (1. - smoothstep(.03, .20, green)) * smoothstep(.025, .10, photo.r);
    float cover = max(.89 * smoothstep(.10, .27, mask.g), grass);
    vec3 ground = photo * .96 + vec3(.014, .013, .010) + vec3(.023, .022, .018) * exp(-dot(photo, vec3(3.)));
    ground = mix(ground, ground * vec3(.80, .92, .76) + vec3(.007, .023, .003), mask.g);
    float wild = .20 + .46 * wood;
    // Dense, unpaved parts of coastal groves support a thin layer of
    // ferns and seedlings. Keep the clipped margin beside paths clear.
    wild += .15 * smoothstep(.65, .94, mask.g) * (1. - smoothstep(-6., -2., road));
    return Habitat(cover, wood, dry, wild, ground);
}

Habitat worldGrass(vec2 mt, vec4 land, float coverage, vec3 photo, bool usePhoto) {
    const Habitat bare = Habitat(0., 0., 0., 0., vec3(0.));
    if (!usePhoto && land.b <= .28)
        return bare;
    if (coverage > 0.) {
        // Blue is also the shelter channel in water. Test the bank first.
        if (land.g > .035 || land.a < .466 || cityRoof(mt * 2.) != 0u)
            return bare;
        RoadPoint lane = nearbyStreet(mt * 2.);
        // When a line is available the actual pavement edge is more
        // precise than the several-metre anti-aliased aerial stroke.
        if (land.r > (lane.radius > 0. ? .43 : .055) || lane.edge < pavementSide(lane) + .28)
            return bare;
        if (land.b > .28) {
            float wood = smoothstep(.79, .93, land.b);
            float lawn = smoothstep(.69, .78, land.b) * (1. - wood);
            vec3 pigment = mix(vec3(.14, .208, .068), vec3(.084, .129, .042), smoothstep(.61, .94, land.b));
            return Habitat(smoothstep(.28, .57, land.b) * coverage, wood, .09, .80 - .63 * lawn, pigment);
        }
    }
    if (!usePhoto)
        return bare;
    float grassy = smoothstep(.041, .107, greenIndex(photo)) * smoothstep(.002, .010, photo.g - photo.b);
    float wood = 1. - smoothstep(.027, .102, photo.g);
    vec3 ground = .50 * photo + .38 * sqrt(photo) + vec3(.011, .013, .006);
    // Dense forests read as cool, dark patches in aerial photography.
    // A red deficit survives blue skylight better than the meadow test.
    float canopy = smoothstep(.39, .86, wood) * smoothstep(.004, .021, photo.g);
    canopy *= smoothstep(.034, .21, (photo.g - photo.r) / (.02 + photo.g + photo.r));
    canopy *= 1. - smoothstep(.87, 1.15, photo.b / (photo.g + .006));
    grassy = max(grassy, .91 * canopy);
    ground = mix(ground, vec3(.076, .105, .041), canopy);
    return Habitat(grassy, wood, .12, .84, ground);
}

float woodland(Habitat site) {
    return smoothstep(.38, .88, site.wood) * smoothstep(.67, .80, site.wild);
}

// The same curled blade appears on the soil and just above it. In
// leaf coordinates, x runs across the midrib and y from stalk to tip.
// Return the edge distance, the signed fold and the secondary veins.
vec3 litterBlade(vec2 p, float seed) {
    float center = .13 * (2. * seed - 1.) * sin(3.14159 * p.y);
    float x = p.x + center;
    float t = clamp((p.y + .80) / 1.8, 0., 1.);
    float phase = (t - .14 * abs(x)) * (5.1 + 3.4 * seed) + .27 * sign(x);
    float tooth = fract(phase * 3.7) - .5;
    float lobe = .71 + .19 * cos(6.28318 * phase) + .04 * tooth;
    float width = mix(.79 + .092 * tooth, lobe, smoothstep(.36, .68, seed));
    float rim = width * sqrt(max(0., 4. * t * (1. - t))) * (1.17 - .33 * t);
    float vein = 1. - smoothstep(.0, .089, abs(fract(phase + .5) - .5));
    return vec3(abs(x) - max(.018, rim), x, vein);
}

// A thin bed of small leaves rests flush with the soil between tufts.
// One jittered cell per leaf, about 10 cm wide. The existing material
// warp breaks up the grid without changing phase across chart edges.
vec3 scatterLitter(vec3 soil, vec2 tile, vec2 warp, float cover, float pixel, float light) {
    vec2 p = tile * 32768. + .26 * warp;
    uvec2 cell = uvec2(mod(floor(p), 32768.));
    vec4 seed = grassRandom((cell.x * 73856093u ^ cell.y * 19349663u) + uvec4(1, 2, 3, 4));
    if (seed.w > cover)
        return soil;
    vec2 d = fract(p) - .5 + .135 * (seed.yz - .5);
    vec2 axis = vec2(cos(seed.x * TAU), sin(seed.x * TAU));
    vec2 local = vec2(dot(d, axis), dot(d, vec2(axis.y, -axis.x)));
    local /= vec2(.127 + .066 * seed.y, .26 + .17 * seed.z);
    if (abs(local.y) > 1. || abs(local.x) > 1.3)
        return soil;
    vec3 blade = litterBlade(local, seed.x);
    float edge = clamp(pixel * 18., .07, .44);
    float mask = 1. - smoothstep(-edge, edge, blade.x);
    float shadow = 1. - smoothstep(.0, edge + .30, blade.x);
    vec3 pigment = mix(vec3(1.12, .41, .20), vec3(2.13, 1.44, .66), seed.z);
    pigment *= light * (.82 + .32 * blade.y + .16 * blade.z);
    return mix(soil * (1. - .34 * shadow), pigment, mask);
}

// Short-cut grass and fallen stems remain visible between individual
// plants. The same two scales of ground cover control the geometry above.
// Warp fine grain around the larger clumps. Integer frequencies keep
// the pattern continuous at tile boundaries.
vec3 grassFloor(vec3 base, vec2 mt, Habitat site, float dist, float footprint, sampler2D grainMap) {
    if (site.cover <= .001 || frame.surfaceOrigin.w < 0. || frame.world.w != 0.)
        return base;
    float cover = site.cover * (1. - smoothstep(48., 112., dist)) * (1. - smoothstep(.13, .62, footprint));
    // Keep the warm average floor colour beyond where a steeply
    // foreshortened sample can still resolve the fine ground pattern.
    float forest = site.cover * woodland(site);
    forest *= (1. - smoothstep(76., 245., dist)) * (1. - smoothstep(1.9, 14., footprint));
    float luminance = dot(base, vec3(.21, .72, .07));
    vec3 coarse = mix(base, vec3(.75, .64, .29) * luminance, forest);
    if (cover <= .001)
        return coarse;
    vec2 tile = fract(mt);
    float patchiness = grassField(tile, 512u) - .5;
    float clump = grassField(tile, 4096u) - .5;
    float pixel = min(footprint, 2.5 * dist * frame.upTan.w / frame.viewport.y);
    float lod = max(0., log2(max(.001, pixel) * 115.));
    vec3 broad = textureLod(grainMap, tile * 96., max(0., lod - 3.)).rgb - .5;
    vec2 warp = textureLod(grainMap, tile * 384. + broad.yz * .06, max(0., lod - 1.)).gb - .5;
    vec2 bladesUV = mat2(1123., -613., 589., 1072.) * tile + warp * .17;
    vec2 fibre = textureLod(grainMap, bladesUV, lod).gb - .5;
    float straw = clamp(.57 - .79 * patchiness + .27 * site.dry, 0., 1.);
    vec3 turf = mix(vec3(.83, .99, .77), vec3(1.09, 1.01, .93), straw);
    float value = 1. + .16 * patchiness + .20 * clump + .17 * broad.r + .13 * warp.x + .21 * (fibre.x + fibre.y);
    // The photographed crowns obscure the floor. Keep their variations
    // in light, shifting damp hollows toward moss and dry gaps to litter.
    float moss = smoothstep(-.24, .18, .71 * clump + .42 * patchiness + .29 * broad.r + .24 * warp.x);
    vec3 floorTint = mix(vec3(.93, .58, .26), vec3(.57, .70, .32), moss);
    float fallen = .0;
    if (frame.season.y > 0.) {
        vec3 cycle = meadowStage(frame.eye.y);
        float litter = cycle.y * smoothstep(-.37, .09, .47 * patchiness - .36 * clump + .31 * broad.r);
        vec3 leaves = mix(vec3(1.37, .62, .32), vec3(1.24, .91, .41), moss);
        fallen = cycle.y * (.16 + .84 * site.wood) * (.52 + .48 * moss);
        floorTint = mix(floorTint, leaves, litter * .84);
        turf *= 1. + litter * (.13 + .52 * site.wood) * vec3(.64, -.21, -.42);
    }
    vec3 coverColor = mix(base * turf, floorTint * luminance, woodland(site));
    if (fallen > .01 && footprint < .12) {
        float sharp = 1. - smoothstep(.019, .12, footprint);
        vec3 litter = scatterLitter(coverColor, tile, warp, fallen, pixel, luminance);
        coverColor = mix(coverColor, litter, sharp);
    }
    return mix(coarse, coverColor * clamp(value, .44, 1.72), cover);
}
#endif
