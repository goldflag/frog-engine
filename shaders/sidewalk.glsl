#ifndef FROG_SIDEWALK
#define FROG_SIDEWALK
#include "road_markings.glsl"

// Plazas are mapped polygons. Stay on a single north-up paving grid
// through the many intersecting footways in front of a station or square.
// Use even repeat counts so a half-bond course also meets the next page.
vec3 plazaFlags(vec2 mt, uint region, vec2 dx, vec2 dy, float footprint, float wet) {
    bool america = region == americanRoad, france = region == frenchRoad;
    bool japan = region == japaneseRoad, italy = region == italianRoad;
    vec2 rows = america  ? vec2(1312.)
                : japan  ? vec2(3280.)
                : france ? vec2(1856., 3616.)
                         : vec2(1352., 2576.);
    vec2 grid = fract(mt) * rows;
    if (!america && !japan)
        grid.x += .5 * mod(floor(grid.y), 2.);
    vec2 size = mapPitch() * 512. / rows;
    vec2 aa = vec2(roadAA(vec2(1., 0.), dx, dy), roadAA(vec2(0., 1.), dx, dy));
    float joint =
        max(roadJoint(grid.x * size.x, size.x, .005, aa.x), roadJoint(grid.y * size.y, size.y, .005, aa.y));
    float detail = 1. - smoothstep(.052, .68, footprint);
    float slab = hash12(floor(grid)) - .5;
    float mottled = textureLod(rockMap, fract(mt) * 111., max(0., log2(max(.002, footprint) * 41.))).x - .5;
    vec3 stone = america ? vec3(.218, .209, .198) : japan ? vec3(.22, .205, .178) : vec3(.238, .228, .216);
    stone *= 1. + .21 * slab * detail - .54 * joint + .24 * mottled;
    if (detail > 0. && hasScans()) {
        int mat = hasDetailScans() && (japan || italy) ? paversScan : concreteScan;
        float repeat = mat == paversScan ? 922. : 255.;
        SurfaceScan scan = detailScan(mat, fract(mt) * repeat, footprint * repeat / (mapPitch() * 512.));
        float light = dot(scan.color, vec3(.24, .66, .10));
        stone *= mix(1., clamp(light, .31, 1.7), .66 * detail);
    }
    return stone * (1. - .28 * wet);
}

// Detectable warning panels follow the apron at a real crossing. In
// Japan a longitudinal strip of fluted tiles guides pedestrians to it.
vec3 guidanceTiles(vec3 stone, vec2 q, vec2 aa, uint region, float approach, float wear) {
    bool japan = region == japaneseRoad;
    bool uk = region == britishRoad;
    bool us = region == americanRoad;
    float near = 1. - smoothstep(.054, .31, max(aa.x, aa.y));
    if (near <= 0. || q.x < .17 || q.x > 2.6)
        return stone;
    float guide = japan ? roadBand(q.x - 1.57, .151, aa.x) : 0.;
    float halfLength = uk ? .96 : us ? .83 : .91;
    float panel = roadBand(q.x - .558, .295, aa.x) * roadBand(approach, halfLength, aa.y);
    float turn = 0.;
    if (japan) {
        turn = roadBand(q.x - 1.14, .43, aa.x) * roadBand(approach, .148, aa.y);
        panel = max(panel, roadBand(q.x - 1.57, .297, aa.x) * roadBand(approach, .298, aa.y));
    }
    float coverage = max(panel, max(turn, guide));
    if (coverage <= 0.)
        return stone;
    vec2 tile = q - vec2(.267, 0.);
    float studX = roadCycle(tile.x - .03, .06);
    float studY = roadCycle(approach, .06);
    float f = max(aa.x, aa.y);
    float dome = roadBand(length(vec2(studX, studY)), .013, f);
    float bump =
        mix(guide * roadJoint(q.x - 1.57, .06, .012, aa.x) + turn * roadJoint(approach, .06, .012, aa.y),
            dome, panel);
    float relief = 1. - smoothstep(.008, .031, f);
    float gap = max(roadJoint(tile.x, .30, .0035, aa.x), roadJoint(approach, .30, .0035, aa.y));
    vec3 tint = uk      ? vec3(.272, .114, .087)
                : us    ? vec3(.301, .145, .088)
                : japan ? vec3(.484, .298, .046)
                        : vec3(.338, .331, .316);
    tint *= 1. + .53 * wear - .69 * gap + .19 * bump + relief * panel * dome * clamp(-55. * studY, -.62, .4);
    return mix(stone, tint, coverage * near);
}

vec3 sidewalkFlags(RoadPoint lane, Approach arm, float crossing, vec2 aa, vec3 grain, float grit, float wear,
                   vec3 aggregate) {
    uint region = roadRegion(lane);
    vec2 q = vec2(lane.edge, lane.along);
    bool uk = region == britishRoad, us = region == americanRoad, jp = region == japaneseRoad;
    bool paris = region == frenchRoad;
    float outer = q.x - .18;
    // Distinct joint patterns: running-bond flags along British kerbs,
    // large square concrete panels in the US, narrower modular pavers
    // in shopping streets. A darker apron receives doors and driveways.
    vec2 size = uk ? vec2(.63, 1.14) : us ? vec2(1.42, 1.42) : jp ? vec2(.605, .605) : vec2(.75, 1.23);
    float shift = uk || region == italianRoad ? .5 * mod(floor(outer / size.x), 2.) : 0.;
    float along = q.y + size.y * shift;
    vec2 cell = floor(vec2(outer, along) / size);
    float slab = hash12(cell + vec2(float(lane.seed & 127u), 1.));
    float joint = max(roadJoint(along, size.y, .006, aa.y), roadJoint(outer, size.x, .005, aa.x));
    float bevel = roadJoint(outer - .008, size.x, .004, aa.x);
    float fine = 1. - smoothstep(.036, .36, max(aa.x, aa.y));
    float base = 1. + (.238 * slab - .114) * fine - .62 * joint + .168 * bevel;
    vec3 stone = uk ? vec3(.236, .221, .201) : us ? vec3(.221, .214, .199) : vec3(.252, .236, .219);
    if (paris) {
        // Parisian footways often carry darker, continuous asphalt behind
        // the cut granite edge. Keep the small stone service course.
        float strip = 1. - smoothstep(.30 - aa.x, .30 + aa.x, outer);
        stone = mix(vec3(.116, .111, .110), vec3(.202, .196, .185), strip);
        base = mix(1., base, strip * .67);
    }
    if (jp) {
        stone = mix(vec3(.256, .210, .155), vec3(.168, .164, .160), smoothstep(.18, .68, slab) * .29);
        float strip = roadBand(outer - .34, .12, aa.x);
        base *= 1. - .31 * strip;
    }
    vec3 color = stone * base * aggregate;
    float stain = smoothstep(.12, .39, wear - .13 * grain.x);
    color *= max(.27, .98 + .28 * grit + .25 * grain.y - .19 * stain);
    // Access panels and their paired lift holes, located in the outer
    // service strip. A whole cover must fit behind a crossing ramp.
    float d = arm.distanceM - crossing;
    if (outer > .083 && outer < .741 && arm.distanceM > 6.3 && fine > .0) {
        vec2 at = vec2(outer - .405, roadCycle(q.y + float(lane.seed & 63u) * .60, 19.2));
        if (abs(at.y) < .62) {
            float border = roadBox(at, vec2(.265, .43), aa);
            float plate = roadBox(at, vec2(.243, .408), aa);
            float holes = roadBand(length(vec2(at.x, abs(at.y) - .33)), .018, max(aa.x, aa.y));
            float ribs = max(roadJoint(at.x + at.y, .064, .006, aa.x + aa.y),
                             roadJoint(at.x - at.y, .064, .006, aa.x + aa.y));
            vec3 steel = vec3(.064, .065, .060) * (.91 + .8 * ribs - .73 * holes + .33 * grit);
            color = mix(color * (1. - .78 * border * fine), steel, plate * fine);
        }
    }
    if (arm.marked || jp)
        color = guidanceTiles(color, q, aa, region, arm.marked ? d : 1.e4, wear);
    return color;
}

// Project the kerb face into the gutter from the observer's side, with
// ramps only at crossings. Lighting resolves the bevel and the narrow
// strip of pavement shaded by the lip separately from the contact groove.
vec3 kerbSurface(vec3 asphalt, vec3 sidewalk, RoadPoint lane, Approach arm, float crossing, vec2 aa, vec3 ray,
                 float grit, float wear, vec3 grain, out vec2 facing, out float shade, inout float iron) {
    float edge = lane.edge;
    float ramp = arm.marked ? 1. - smoothstep(.58, 1.87, abs(arm.distanceM - crossing)) : 0.;
    float lift = .128 * (1. - .95 * ramp);
    float front = dot(ray.xz, lane.outward);
    float face = min(.37, lift * max(.0, front) / max(.098, abs(ray.y)));
    float foot = edge + face;
    float wall = roadBand(edge + .5 * face, .5 * face, aa.x);
    float lip = roadBand(edge - .09, .09, aa.x);
    float gutter = roadBand(foot + .227, .227, aa.x);
    float seam = roadBand(foot + .451 + .014 * grain.x, .014, aa.x);
    float seam2 = roadBand(foot + .014, .014, aa.x);
    float joints = roadJoint(lane.along, 1.16, .008, aa.y);
    float falloff = 1. - smoothstep(.025, .35, abs(foot));
    vec3 channel =
        vec3(.14, .135, .123) * max(.36, .87 + .49 * wear + .31 * grit - .19 * falloff - .37 * joints);
    float drain = arm.distanceM - 6.64;
    if (arm.incoming > 0. && abs(foot + .236) < .41 && abs(drain) < .62)
        channel = roadDrain(channel, vec2(foot + .236, drain), aa, wear, iron);
    float glint = roadBand(edge - .025, .013, aa.x);
    float divide = roadBand(edge - .169, .012, aa.x);
    vec3 kerb = vec3(.251, .248, .233) *
                max(.23, 1. + .45 * grit + .32 * grain.z - .60 * joints + .36 * glint - .49 * divide);
    kerb *= 1. - wall * (.62 + .18 * falloff);
    float roadway = 1. - smoothstep(-aa.x, aa.x, edge);
    vec3 result = mix(asphalt, channel, gutter * (1. - .48 * ramp)) * (1. - .65 * max(seam, seam2));
    result = mix(sidewalk, result, roadway);
    result = mix(result, kerb, max(lip * (1. - .69 * ramp), wall));
    float castM = min(.69, lift * max(0., dot(lane.outward, frame.sun.xz)) / max(.16, frame.sun.y));
    shade = roadBand(foot + castM * .5, castM * .5, aa.x);
    facing = -lane.outward * (1.92 * wall + .08 * glint);
    return result * (1. - .34 * falloff - .16 * wall);
}
#endif
