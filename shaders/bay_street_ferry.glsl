#ifndef FROG_BAY_FERRY
#define FROG_BAY_FERRY
#include "bay_street_ferry_site.glsl"

// The two tree rows turn with The Embarcadero. Index the surveyed wells
// by nearest station, keeping their centres in the tree catalogue's frame.
// Select four positions at a time. On Metal a dynamically indexed local
// array allocates scratch for every terrain fragment, even outside SF.
vec2 sfPalmOffset(vec2 q) {
    int slot = q.x < 10. ? clamp(int(round((q.x + 98.9) / 8.8)), 0, 10)
                         : clamp(int(round((q.x - 33.6) / 8.62)), 0, 8) + 11;
    vec4 x = slot < 4    ? vec4(-98.9, -89.4, -80.4, -71.5)
             : slot < 8  ? vec4(-63.7, -55.2, -45.8, -37.)
             : slot < 12 ? vec4(-28.6, -20.2, -11., 33.6)
             : slot < 16 ? vec4(42.5, 51.1, 59.5, 68.)
                         : vec4(77.5, 85.5, 94.5, 102.6);
    vec4 y = slot < 4    ? vec4(75.4, 76.4, 78.8, 81.2)
             : slot < 8  ? vec4(82.6, 83.8, 85.5, 86.9)
             : slot < 12 ? vec4(88., 88.5, 88.7, 87.5)
             : slot < 16 ? vec4(86.1, 84.5, 83.3, 80.6)
                         : vec4(78.3, 76.3, 73.6, 70.2);
    return q - vec2(x[slot & 3], y[slot & 3]);
}

vec3 sfPalmWell(vec3 ground, vec2 q, vec2 aa, float grit, inout float iron) {
    float r = length(q);
    if (r > 1.81)
        return ground;
    float w = dot(aa, abs(q)) / max(.01, r) + .0003;
    float cover = roadBand(r, 1.28, w);
    float rim = roadBand(r - 1.32, .048, w);
    float opening = roadBand(r, .59, w);
    float angle = atan(q.y, q.x + .0001);
    float slots = roadJoint(angle, .06544985, .013, w / max(.5, r)) * (1. - roadJoint(r, .214, .015, w));
    float rings = roadBand(r - 1.23, .008, w) + roadBand(r - .636, .008, w);
    vec3 metal = vec3(.066, .061, .054) * (1. + .44 * grit - .86 * slots + .56 * rings);
    vec3 soil = vec3(.069, .039, .022) * max(.22, 1. + grit);
    iron = max(iron, cover - opening);
    ground *= 1. - .42 * rim;
    return mix(ground, mix(metal, soil, opening), cover) * smoothstep(.19, .61, r);
}

// Street trees in the promenade and the median sit in small, sand-filled
// wells. Positions are in the same local chart as the existing trunks.
vec3 sfQuayWell(vec3 ground, vec2 q, vec2 aa, float grit) {
    bool front = q.y < 30.;
    vec2 d;
    if (q.x < 0.) {
        int i = clamp(int(round((q.x + 90.3) / 8.7)), 0, 6);
        if (front) {
            vec4 x = i < 4 ? vec4(-90.3, -81.9, -73.1, -63.9) : vec4(-55.6, -46.5, -38.4, -38.4);
            vec4 y = i < 4 ? vec4(19.9, 20., 20., 20.2) : vec4(20.2, 19.9, 20.3, 20.3);
            d = q - vec2(x[i & 3], y[i & 3]);
        } else {
            vec4 x = i < 4 ? vec4(-90.4, -81.8, -73., -63.8) : vec4(-55.3, -46.6, -38.3, -38.3);
            vec4 y = i < 4 ? vec4(52.4, 52.2, 52.1, 52.3) : vec4(52.1, 52.4, 52.4, 52.4);
            d = q - vec2(x[i & 3], y[i & 3]);
        }
    } else {
        int i = clamp(int(round((q.x - 49.3) / 8.75)), 0, 5);
        if (front) {
            vec4 x = i < 4 ? vec4(49.3, 58.2, 67., 75.8) : vec4(84.1, 93.1, 93.1, 93.1);
            vec4 y = i < 4 ? vec4(20.4, 20.4, 20.4, 19.9) : vec4(19.9, 19.1, 19.1, 19.1);
            d = q - vec2(x[i & 3], y[i & 3]);
        } else {
            vec4 x = i < 4 ? vec4(49.5, 58.4, 67.2, 75.9) : vec4(93.5, 93.5, 93.5, 93.5);
            vec4 y = i < 4 ? vec4(55., 55., 54.4, 53.9) : vec4(51.5, 51.5, 51.5, 51.5);
            d = q - vec2(x[i & 3], y[i & 3]);
        }
    }
    float r = length(d);
    float w = max(aa.x, aa.y);
    vec3 soil = vec3(.187, .135, .082) * max(.24, 1. + grit);
    ground = mix(ground, soil, roadBand(r, .915, w));
    ground *= 1. - .61 * roadBand(r - .95, .044, w) - .20 * roadBand(r - .84, .084, w);
    return ground * mix(.25, 1., smoothstep(.12, .62, r));
}

// Harry Bridges Plaza. Pale bands line up with the clock, dark bands
// feature pairs of interrupted light inlays. Two octagonal roundels.
vec3 sfGranite(vec2 q, vec2 aa, float grit) {
    float u = q.x - .75;
    float t = u + sign(u) * .12 * max(0., abs(u) - 26.);
    float x = abs(roadCycle(t, 9.74));
    float pale = roadBand(x, 2.34, aa.x);
    float inlay = roadBand(x - 3.01, .68, aa.x) * roadJoint(q.y - .65, 3., .115, aa.y);
    vec3 stone = mix(vec3(.128, .133, .136), vec3(.321, .304, .281), max(pale, inlay));
    vec2 d = abs(q - vec2(q.x < 0. ? -24.4 : 33.3, 61.1));
    float r = max(max(d.x, d.y), .7071 * (d.x + d.y));
    float toe = 1. - smoothstep(6.1, 6.82, r);
    return stone * (1. - toe * (.57 - .16 * grit));
}

// Coursed clay pavers flanking the striped walk down Market.
vec3 sfMarket(vec2 q, vec2 aa, vec3 base, float detail, inout float panels) {
    vec2 a = vec2(q.x - .166 * q.y + .82, q.y + .166 * q.x);
    float w = aa.x + .166 * aa.y;
    float stone = roadBand(a.x, 6.91, w);
    float edge = roadBand(abs(a.x) - 7.22, .307, w);
    float stripe = roadJoint(a.y - .42, 4.32, 1.05, aa.y + .166 * aa.x);
    vec3 marble = mix(vec3(.125, .126, .124), vec3(.34, .326, .306), stripe);
    vec2 b = a / vec2(.236, .118);
    b.x += .5 * mod(floor(b.y), 2.);
    float brick = hash12(floor(b));
    float fine = 1. - smoothstep(.008, .094, max(aa.x, aa.y));
    vec2 px = (aa + .166 * aa.yx) / vec2(.236, .118);
    float grout = max(roadJoint(b.x, 1., .016, px.x), roadJoint(b.y, 1., .031, px.y));
    float lip = max(roadJoint(b.x - .032, 1., .014, px.x), roadJoint(b.y - .066, 1., .027, px.y));
    vec3 clay = vec3(.225, .113, .082) * mix(1., .76 + .48 * brick - .52 * grout + .28 * lip, fine);
    float plaza = smoothstep(21.8 - w, 22. + w, a.x);
    vec3 ground = mix(clay, base, plaza);
    // Circular setts and a dark outer edge at the foot of the plaza.
    float r = length(q - vec2(-35.2, 114.1));
    float disc = roadBand(r, 7.45, w);
    ground = mix(ground, vec3(.211, .198, .174), disc);
    panels = max(max(stone, edge), max(disc, plaza));
    return mix(ground, mix(marble, base, edge), max(stone, edge)) *
           mix(1., 1. - .39 * roadBand(r - 6.17, .044, w), detail);
}

// The midblock crossings cut the curb all the way across the two reserved
// pedestrian approaches, independently of the nearest street segment.
float sfFerryCross(vec2 q, vec2 aa) {
    float a = roadBox(q - vec2(.5, 34.55), vec2(12.43, 8.52), aa);
    float b = roadBox(vec2(q.x - .166 * q.y + .82, q.y + .092 * (q.x - 13.) - 80.), vec2(6.74, 8.51),
                    aa + .166 * aa.yx);
    return max(a, b);
}

vec3 sfWarning(vec3 base, vec2 p, vec2 aa, float pad, vec3 grain) {
    if (pad <= 0.)
        return base;
    float w = max(aa.x, aa.y);
    vec2 stud = (fract(p / .059 + .5) - .5) * .059;
    float dome = roadBand(length(stud), .012, w);
    float tilt = clamp(stud.y * 120., -1., 1.) * (1. - smoothstep(.006, .021, w));
    float cut = roadJoint(p.x, .61, .004, aa.x);
    vec3 tile =
        vec3(.546, .326, .059) * mix(vec3(1.), grain, .39) * (1. + dome * (.60 * tilt - .11) - .43 * cut);
    return mix(base, tile, pad);
}

// Occlusion under the sphere at the nearest six-metre station.
float sfBollardContact(vec2 q) {

    float i = clamp(round(q.x / 6.), -9., 10.);
    int k = int(i) + 9;
    vec4 v = k < 4    ? vec4(66.84, 68.19, 69.54, 70.53)
             : k < 8  ? vec4(71.24, 71.95, 72.66, 72.96)
             : k < 12 ? vec4(73., 73.04, 0., 0.)
             : k < 16 ? vec4(0., 71.92, 71.24, 70.56)
                      : vec4(69.67, 68.59, 67.29, 65.61);
    float r = length(q - vec2(i * 6., v[k & 3]));
    return 1. - .83 * (1. - smoothstep(.18, .61, r));
}

void sfFerryPaving(inout vec3 surface, inout float roadway, inout float iron, BayLane lane, vec2 q, vec2 aa,
                   float blend, vec3 concrete, float wear, float grit, float detail, float crossing,
                   float bed) {
    float u = q.x, v = q.y;
    float w = max(aa.x, aa.y);
    float urban = sfUrban(lane.kind) ? 1. - smoothstep(.21 - aa.y, .21 + aa.y, lane.edge) : 0.;
    if (crossing > 0. && sfUrban(lane.kind))
        urban = mix(urban, roadway, crossing);
    float pale = roadJoint(v - 17.4, 4.8, .33, aa.y);
    vec3 base = mix(vec3(.287, .26, .217), vec3(.338, .331, .304), pale);
    if (v > 48. && v < 80. && abs(u) < 110.)
        base = mix(base, sfGranite(q, aa, grit), roadBox(q - vec2(0., 63.25), vec2(105., 12.05), aa));
    float panels = 1.;
    if (v > 85.) {
        float start = u < -6. ? 109.5 : 86.4;
        float clay = smoothstep(start - .19, start + .19, v);
        vec3 market = sfMarket(q, aa, base, detail, panels);
        base = mix(base, market, clay);
        panels = mix(1., panels, clay);
    }
    // Filter each joint separately to retain transverse seams in a low view.
    float kerf = max(roadJoint(u, 1.2, .006, aa.x), roadJoint(v, 1.2, .006, aa.y));
    float bevel = max(roadJoint(u - .014, 1.2, .008, aa.x), roadJoint(v - .014, 1.2, .008, aa.y));
    float panel = hash12(floor(q / 1.2)) - .5;
    base *= concrete * (1. + panels * (-.52 * kerf + .19 * bevel + .151 * panel * detail));
    if (bed > -.64) {
        float curb = roadBand(bed + .173, .175, w);
        vec3 turf = mix(vec3(.095, .143, .031), vec3(.176, .179, .056), smoothstep(-.46, .41, wear));
        turf *= concrete * max(.39, .81 + .62 * grit + .18 * smoothstep(.0, .51, bed));
        base = mix(base, vec3(.305, .296, .253) * concrete, curb);
        base = mix(base, turf, smoothstep(-w, w, bed));
        base *= 1. - .39 * roadBand(bed - .03, .054, w);
    }
    float track = roadBand(lane.rail, 1.74, aa.y);
    if (track > 0.) {
        float groove = roadBand(lane.rail - .718, .094, aa.y);
        float crown = roadBand(lane.rail - .74, .033, aa.y);
        float slit = roadJoint(q.x, 3.6, .014, aa.x);
        float rust = roadBand(lane.rail - .718, .217, aa.y);
        vec3 slab = vec3(.172, .169, .16) * concrete * (1. - .47 * slit) * (1. - vec3(.12, .25, .32) * rust);
        base = mix(base, slab * (1. - .88 * groove) + vec3(.25, .24, .22) * crown, track);
        iron = max(iron, groove);
    }
    float platform = max(roadBox(q - vec2(-34.5, 42.17), vec2(18.5, .29), aa),
                         roadBox(q - vec2(37.5, 51.75), vec2(18.5, .29), aa));
    base = sfWarning(base, q, aa, platform, concrete);
    float cover = blend * max(1. - urban, track);
    surface = mix(surface, base, cover);
    roadway *= 1. - cover;
    // The trail bends inland past the stop in front of the building.
    float y = v - 24.5 - 3.8 * (1. - smoothstep(18.8, 33.4, abs(u)));
    float bike = roadBand(y, 1.25, aa.y) * (1. - smoothstep(95., 105., abs(u))) * (1. - crossing);
    float edge = roadBand(abs(y) - 1.18, .063, aa.y);
    float green = max(roadJoint(u, 2.6, .82, aa.x), smoothstep(18., 22., abs(u)));
    float paint = clamp(.903 + .38 * wear, .35, 1.);
    vec3 cycle = mix(vec3(.092, .112, .104), vec3(.035, .244, .132), green);
    surface = mix(surface, mix(cycle, vec3(.66, .63, .58), edge) * concrete, bike * blend * paint);
    if (crossing > 0. && sfUrban(lane.kind)) {
        float stripe = v < 52. ? roadJoint(v - 27., 1.56, .36, aa.y)
                               : roadJoint(v + .092 * (u - 13.) - 80., 1.67, .35, aa.y + .092 * aa.x);
        surface = mix(surface, vec3(.67, .643, .597) * concrete, blend * paint * crossing * stripe * roadway);
        float warning = roadBand(lane.edge - .43, .30, aa.y) * crossing;
        surface = sfWarning(surface, vec2(u, lane.edge), aa, warning, concrete);
    }
    if (v > 63. && v < 76. && abs(u) < 64.)
        surface *= sfBollardContact(q);
    if ((abs(v - 20.) < 2.5 || abs(v - 53.) < 4.) && abs(u) > 35.)
        surface = sfQuayWell(surface, q, aa, grit);
    if ((abs(v - 41.03) < 1.5 && abs(u + 34.55) < 17.2) || (abs(v - 53.38) < 1.5 && abs(u - 37.57) < 17.2)) {
        vec2 d = q - (u < 0. ? vec2(-34.55, 41.03) : vec2(37.57, 53.38));
        d.x = roadCycle(d.x, 3.36);
        surface *= mix(.40, 1., smoothstep(.084, .38, length(d)));
    }
    if (v > 66. && v < 94.)
        surface = sfPalmWell(surface, sfPalmOffset(q), aa, grit, iron);
}
#endif
