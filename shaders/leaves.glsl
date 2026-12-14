#ifndef FROG_LEAVES
#define FROG_LEAVES
#include "shoot.glsl"
layout(location = 1) in vec2 uv;
layout(location = 2) flat in uvec2 tile;
layout(location = 5) flat in float fade;
layout(location = 6) in vec3 cap;
layout(location = 7) in vec2 detailUV;
layout(location = 9) flat in vec4 growthStage;
layout(location = 11) flat in float elevation;
#include "phenology.glsl"
#include "phenology_wood.glsl"
#include "phenology_color.glsl"

// Leaves with a branched silhouette need holes even at the distance
// where their individual leaflets have fallen below a pixel.
float palmNoise(float a) {
    float b = fract(a * .1031);
    b *= b + 33.3;
    return fract(2. * b * b);
}

vec4 palmLeaf(float footprint) {
    float u = uv.x * 2. - 1.;
    float x = abs(u);
    float y = uv.y;
    float detail = 1. - smoothstep(3.1, 15.6, footprint);
    if (tile.x == 17u) {
        // A row of separate drooping fronds in elevation, then radial
        // spokes in plan. Leave the stem exposed below the canopy.
        float y0 = cap.y;
        float s = float((tile.y >> 12u) & 7u) * .31;
        float a = atan(y0 + .00001, u);
        float r = length(vec2(u, y0));
        float edge = .75 + .15 * cos(a * 13. + s) + .086 * cos(a * 27. - s);
        float sweep = fract(3.2 * y0 + 4.6 * x * x - .91 * x + s + .2 * sign(u));
        float gap = abs(sweep - .5) * 2.;
        float veil = smoothstep(.036, .29, x) * (1. - cap.z);
        float tip = (r - edge) + (.28 * gap - .16 - .12 * x) * veil;
        float floorY = -.24 - .62 * x + .18 * gap;
        if (tip > 0. || y0 < floorY - cap.z) {
            if (x * 1.13 > cap.x || y0 > .09 || cap.z > .86)
                discard;
            return vec4(.5 + .47 * u / max(.01, cap.x), .5, .085, 1.);
        }
        return vec4(.5 + .37 * u, .5 + .30 * y0, .53 + .22 * (gap + .25 * y0), 1.);
    }
    float seed = cap.x * 191.;
    // Date strings hang in clusters. Resolve individual fruits only
    // while the tiny gaps between them span several samples.
    if (tile.x == 21u) {
        float width = .067 + .82 * smoothstep(.24, .71, y);
        float twig = u * 7.7 / width + .31 * sin(9. * y + seed) + .21 * sin(17. * y + 2. * seed);
        float strand = palmNoise(floor(twig) + seed + 17.);
        float end = .69 + .30 * strand - .089 * x;
        float vertical = y * (28. + 7. * strand) + 7. * strand;
        float light = palmNoise(floor(twig) + 27. * floor(vertical) + seed);
        float side = mod(floor(vertical), 2.) - .5;
        vec2 offset = vec2(fract(twig), fract(vertical)) - .5;
        float stem = abs(offset.x);
        offset.x -= (.35 + .17 * light) * side;
        offset.y -= side * offset.x;
        offset *= vec2(4.73, 2.41);
        float edge = dot(offset, offset);
        if (x > width || y > end || (stem > .067 && edge * detail > 1.))
            discard;
        float value = mix(.58, .84, light) - .21 * detail * min(1., edge);
        return vec4(.5 + .24 * clamp(offset, -1., 1.) * detail, value, 1.);
    }
    bool fan = tile.x == 20u;
    float rib = mix(.044, .003, y);
    float chord;
    float slot;
    if (fan) {
        vec2 disk = vec2(u * .88, (y - .59) * 2.49);
        slot = atan(disk.x, disk.y + .0001) * 10.8 + seed;
        float ragged = palmNoise(floor(slot) + 13.);
        chord = length(disk) + (.16 + .47 * cap.z) * ragged + max(.0, (.55 - y) * 7.);
        rib *= 1.62;
    } else {
        // Alternating pinnules attach to a bent central rachis. Shift
        // their insertion height and angle along and across the leaf.
        float slope = .092 + .078 * cap.x;
        float base = y - slope * x * (.47 + .56 * y + .75 * y * y) * (1. - .22 * x);
        slot = base * (78. + 23. * cap.x) + seed + .41 * sign(u);
        slot += .78 * sin(slot * .16 + seed) + x * (1.15 * sin(slot * .27 + seed) + .37 * x * sin(1.17 * slot));
        rib *= 1.35;
        float outside = sin(3.14159 * clamp((base - .048) * 1.11, 0., 1.));
        chord = x / max(.001, .33 * outside + .67 * sqrt(max(0., outside)));
        chord += .27 * palmNoise(floor(slot) + 13.) + 1.50 * max(0., y - .73);
        chord += .26 * smoothstep(.37, .99, palmNoise(floor(slot * .37)));
    }
    float ridge = abs(fract(slot) - .5) * 2.;
    float light = palmNoise(floor(slot));
    float stem = 1. - smoothstep(.64 * rib, 1.24 * rib, x);
    float split = fan ? smoothstep(.27, .98, chord + .46 * cap.z) : .72 + .37 * chord;
    float tip = 1. - .14 * smoothstep(.58, .84, chord) - .78 * smoothstep(.80, 1., chord);
    float keep = ((fan ? .80 : .72) + .27 * (.5 - light)) * tip;
    if (x >= rib && (chord > 1. || ridge * detail * split > keep))
        discard;
    float tint = mix(.59, .84, light) - .11 * cap.y + .26 * detail * (.5 - ridge);
    // A pleat catches light on one side of each leaflet.
    float twist = mix(light - .5, fract(slot) - .5, .52);
    return vec4(.5 + .29 * u + .34 * detail * twist, .5 + .17 * y + .32 * detail * twist, tint + .13 * stem, 1.);
}

// The right half of the wide pack adds four projections to each of
// the twelve original silhouettes at the left.
vec4 crownView(vec2 cell, vec2 at, float view, float lod, float pad) {
    if (view < .5)
        return textureLod(foliageAtlas, (cell + at) * vec2(.125, .25), lod);
    if (view > 3.5) {
        // The final projection is stationary in the chart, even at the
        // pole of the camera orbit when its horizontal direction flips.
        if (max(abs(cap.x - .5), abs(cap.y - .5)) > .5)
            return vec4(0.);
        at = clamp(cap.xy, pad, 1. - pad);
    }
    vec2 quadrant = vec2(mod(view - 1., 2.), floor((view - 1.) * .5));
    vec2 address = cell + vec2(4., 0.) + .5 * (quadrant + at);
    return textureLod(foliageAtlas, address * vec2(.125, .25), max(0., lod - 1.));
}

// The atlas stores coverage-weighted moments. Recover their mean after
// mip filtering, and keep all taps inside this tree's tile.
vec4 foliage(float coverage) {
    bool shoot = tile.x >= 12u;
    bool small = shoot && !(tile.x == 12u && wideFoliage());
    float pixels = small ? 256. : 512.;
    vec2 dx = dFdx(uv) * pixels, dy = dFdy(uv) * pixels;
    float footprint = max(dot(dx, dx), dot(dy, dy));
    // A narrow spray seen edge-on can span many texels across its width
    // while a leaf is still resolved along the twig. Limit the blur on
    // that shorter axis so a coarse mip cannot fill in the whole sheet.
    float area = abs(dx.x * dy.y - dx.y * dy.x);
    float ratio = area / max(.00001, footprint);
    float limit = min(footprint, 2.8 * area);
    float lod = clamp(.5 * log2(max(1., limit)) - .29, 0., small ? 5. : 6.);
    float border = exp2(ceil(lod)) * (.51 / pixels);
    // Complementary screen masks exchange solid branches for the
    // impostor. They never put two superimposed trunks in one pixel.
    if (abs(coverage) < 1.) {
        float keep = fract(52.982 * fract(dot(gl_FragCoord.xy, vec2(.06711056, .00583715))));
        if (coverage > 0. ? keep >= coverage : keep < 1. + coverage)
            discard;
    }
    if (tile.x == 16u || tile.x == 18u)
        return vec4(.5, .5, .091, 1.);
    if (tile.x >= 17u)
        return palmLeaf(max(abs(dx.y), abs(dy.y)));
    vec4 bud = vec4(0.);
    float cutoff = 1.;
    if (growthStage.x > 0.) {
        vec2 offset = vec2(tile.x & 3u, tile.x >> 2);
        vec2 at = clamp(uv, border, 1. - border);
        float blend = 0.;
        if (tile.x == 12u) {
            bud = sampleShoot(cap.xy, at, lod);
        } else if (tile.x == 14u) {
            vec2 st = offset + .5 * (cap.xy + at);
            bud = textureLod(foliageAtlas, foliageAddress(st * .25), lod);
        } else if (wideFoliage()) {
            float view = min(4., elevation * 4.);
            float low = min(3., floor(view));
            blend = smoothstep(.05, .95, view - low);
            if (blend < 1.)
                bud = crownView(offset, at, low, lod, max(.002, border));
            if (blend > 0.)
                bud = mix(bud, crownView(offset, at, low + 1., lod, max(.002, border)), blend);
        } else {
            bud = textureLod(foliageAtlas, foliageAddress((offset + at) * .25), lod);
            if (cap.z > 0.) {
                vec2 plan = vec2((tile.y >> 18u) & 1u, (tile.y >> 8u) & 1u);
                vec2 st = .5 * (plan + clamp(cap.xy, border, 1. - border));
                vec4 crown = textureLod(foliageAtlas, (vec2(3.) + st) * .25, max(0., lod - 1.));
                if (max(abs(cap.x - .5), abs(cap.y - .5)) > .5)
                    crown = vec4(0.);
                bud = mix(bud, crown, cap.z);
            }
        }
        // Coarser mips average fine twigs with sky. Ease the cutoff so
        // supporting boughs persist as the near detail fades out.
        cutoff = mix(shoot ? .58 : .54, .36, smoothstep(2., 6., lod - (shoot && !small ? 1. : 0.)));
        cutoff -= .30 * blend * (1. - blend);
        if (shoot)
            cutoff += .76 * (1. - smoothstep(.29, .59, ratio));
    }
    if (growthStage.x < 1. && (bud.a < cutoff || growthStage.x < packetRank(shoot, bud.b)))
        return dormantWood(shoot, sqrt(limit) / pixels);
    if (bud.a < cutoff)
        discard;
    return vec4(bud.rgb / max(bud.a, .001), bud.a);
}
#endif
