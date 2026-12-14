#ifndef FROG_PAVEMENT
#define FROG_PAVEMENT
#include "skyline.glsl"
#include "materials.glsl"
#include "sidewalk.glsl"

float paintStrip(float x, float radius, float filterSize) {
    float w = max(.001, filterSize);
    return clamp((radius + w - abs(x)) / (2. * w), 0., min(1., radius / w));
}
float repeatingJoint(float p, float stepM, float width, float footprint) {
    float x = (fract(p / stepM + .5) - .5) * stepM;
    return paintStrip(x, width, footprint) * (1. - smoothstep(.09, .49, footprint / stepM));
}

#include "shibuya.glsl"

vec3 pavement(vec3 coarse, vec2 mt, float green, vec3 ray, vec2 dx, vec2 dy, float footprint, float dist,
              vec3 light, float wet, float night, out float gloss) {
    gloss = 0.;
    if (dist > 1550. || footprint > 5.)
        return coarse;
    float plaza;
    RoadPoint lane = nearbyStreet(mt, plaza);
    vec2 crossing = scrambleOffset(mt), stripes = vec2(0.);
    float scramble = 0.;
    if (max(abs(crossing.x), abs(crossing.y)) < 57.) {
        scramble = 1. - smoothstep(32., 57., length(crossing));
        if (scramble > 0.)
            scrambleJunction(crossing, scramble, clamp(.43 * footprint, .004, .17), lane, stripes);
    }
    if (scramble > .95)
        lane.seed = japaneseRoad << 8u;
    float detail = (1. - smoothstep(590., 1550., dist)) * (1. - smoothstep(1.1, 5., footprint));
    vec2 oxford = vec2(1.e4);
    if (all(lessThan(abs(frame.mercator.xy * 2. - vec2(8185., 5447.)), vec2(5.)))) {
        oxford = oxfordOffset(mt);
        plaza = max(plaza, oxfordPlaza(oxford));
    }
    plaza *= 1. - scramble;
    if (plaza > 0. && lane.edge > -1.6) {
        vec3 flags = plazaFlags(mt, roadRegion(lane), dx, dy, footprint, wet);
        if (abs(oxford.x) < 43. && abs(oxford.y) < 8.) {
            vec2 localAA =
                vec2(roadAA(vec2(.98058, -.196116), dx, dy), roadAA(vec2(.196116, .98058), dx, dy));
            flags = oxfordApproach(flags, oxford, mt, localAA, footprint, wet);
        }
        coarse = mix(coarse, light * flags, plaza * detail);
    }
    if (lane.edge > 7.98)
        return coarse;
    bool track = (lane.style & 8192u) != 0u;
    bool path = lane.radius < 1.35;
    bool gravel = (lane.seed & 2048u) != 0u;
    bool street = (lane.style & 57344u) == 0u && lane.radius >= 3.7 && !gravel;
    bool setts = street && (lane.seed & 128u) != 0u;
    uint region = roadRegion(lane);
    bool japan = region == japaneseRoad;
    bool paris = region == frenchRoad;
    float side = pavementSide(lane);
    float edge = lane.edge;
    // A separately mapped sidewalk often takes over from the road
    // near a shop. Carry both surfaces to the actual facade so that
    // the gap between a kerb and a shop never reveals the aerial mask.
    bool apron = path && !gravel && green < .19 && (lane.seed & 128u) == 0u;
    if ((street || apron) && edge > side - .51 && green < .34) {
        float reach = apron ? 4.51 : 7.54;
        float probe = clamp(reach - .42 - edge, .0, 4.2);
        uint roof = cityRoof(mt + lane.outward * (probe / (mapPitch() * 512.)));
        if ((roof >> 5u) > 0u || (cityRoof(mt) >> 5u) > 0u)
            side = reach;
    }
    if (edge > side + .38)
        return coarse;
    float park = smoothstep(.17, .51, green);
    float fade = (1. - smoothstep(side - .47, side + .37, edge)) * detail;
    if (path && (lane.seed & 128u) == 0u)
        fade *= 1. - plaza;
    if (street)
        fade *= 1. - plaza * smoothstep(1.96, 3.64, edge);
    if (fade <= 0.)
        return coarse;
    vec2 xz = vec2(-lane.forward.y, lane.forward.x);
    vec2 aa = vec2(roadAA(xz, dx, dy), roadAA(lane.forward, dx, dy));
    float sideAA = max(aa.x * .64, roadAA(lane.outward, dx, dy));
    vec2 curbAA = vec2(sideAA, aa.y);
    float road = 1. - smoothstep(-sideAA, sideAA, edge);
    float radius = lane.radius;
    vec2 q = vec2(lane.across, lane.along);
    float x = abs(q.x);
    float phase = float(lane.seed & 127u) / 127.;
    Approach arm = scramble > .015 ? noApproach : roadApproach(lane, mt);
    float halfWalk = crossHalfWidth(region, arm, lane);
    float center = crossingCentre(halfWalk);

    // Large patching, aggregate, fine grain. Keep every world-space
    // repeat integral so crossing a page or a chart origin stays stable.
    float small = 1. - smoothstep(.044, .34, footprint);
    float fine = 1. - smoothstep(.31, 1.62, footprint);
    vec2 p = fract(mt);
    float lod = log2(max(.001, footprint) * 145.);
    vec3 broad = textureLod(rockMap, p * 47., max(0., lod - 4.)).rgb - .5;
    vec3 grain = textureLod(rockMap, p * 376., max(0., lod - 1.2)).rgb - .5;
    vec3 gritMap = textureLod(rockMap, p * 2077., max(0., lod + 1.99)).rgb - .5;
    float patches = (broad.r + .34 * broad.g) * fine;
    float grit = (.44 * grain.x + .22 * grain.y + .72 * gritMap.x + .5 * gritMap.z) * fine;
    float wear = clamp(.42 * patches + .54 * grain.y + grit, -.84, .73);
    vec2 micro = (.042 * grain.yz + .061 * gritMap.yz) * small;
    float rough = .78;
    vec3 aggregate = vec3(1.);
    if (hasScans() && small > 0. && !track) {
        bool walk = (street && edge > .02) || (path && !gravel && park < .46);
        bool full = hasDetailScans();
        int material = asphaltScan;
        vec2 coord = p * 867.;
        float scale = 2.;
        if (gravel && full) {
            material = shingleScan;
            coord = p * 749.;
            scale = 2.5;
        } else if (setts && !walk && full) {
            material = cobbleScan;
            coord = q / 2.5;
            scale = 2.5;
        } else if (walk) {
            if ((japan || region == italianRoad) && full) {
                material = paversScan;
                coord = (q - vec2(sign(q.x) * (radius + .175), 0.)) / 2.;
            } else if (paris) {
                if (full && !path && edge < .49) {
                    material = cobbleScan;
                    coord = q / 2.5;
                    scale = 2.5;
                }
            } else {
                material = concreteScan;
                scale = region == americanRoad ? 8.52 : 3.78;
                coord = vec2(path ? q.x : edge - .18, lane.along) / scale;
            }
        }
        SurfaceScan scan = detailScan(material, coord, footprint / scale);
        float grey = dot(scan.color, vec3(.22, .69, .09));
        float amount = material == cobbleScan ? .94 : walk ? .65 : .46;
        aggregate = mix(aggregate, clamp(mix(vec3(grey), scan.color, .34), .27, 2.1), amount * small);
        vec2 relief = material == asphaltScan
                          ? scan.slope
                          : (walk ? lane.outward : xz) * scan.slope.x + lane.forward * scan.slope.y;
        float gain = material == cobbleScan ? .48 : .13;
        micro += relief * (gain * small);
        rough = mix(rough, scan.rough, small);
        wear = clamp(wear + .31 * (grey - 1.), -.85, .73);
        aggregate *= clamp(1. + dot(relief, beamDirection().xz) * gain * 1.18 * small, .52, 1.45);
    }

    // Tyres polish the wheel tracks while old utility cuts introduce
    // variations across a lane. Preserve those marks in overcast light.
    float pitch = radius > 5.3 ? radius * .5 : radius;
    float tire = radius > 5.3 ? abs(x - pitch) : x;
    float rubber = (1. - smoothstep(.09, .42, abs(abs(tire - pitch * .5) - .78))) * fine;
    rubber *= smoothstep(-1., 8., arm.distanceM);
    vec3 bitumen = mix(vec3(.075, .077, .083), vec3(.134, .127, .120), .44 + .59 * patches + .11 * phase);
    vec3 asphalt = bitumen * (.99 + .34 * grit + .14 * patches - .145 * rubber) * aggregate;
    float iron = 0.;
    vec2 facing = vec2(0.);
    float shade = 0.;
    vec3 base = asphalt;
    if (track) {
        bool tram = (lane.seed & 128u) != 0u;
        float sleeper = roadJoint(q.y, .64, .117, aa.y);
        float rail = roadBand(x - .718, .043, aa.x);
        base = tram ? asphalt : mix(vec3(.10, .092, .086) * (1. + grit), vec3(.057, .047, .036), sleeper);
        if (tram)
            base *= 1. - .82 * roadBand(x - .672, .038, aa.x);
        iron = rail;
        base = mix(base, vec3(.33, .30, .26), rail);
    } else if (path) {
        // Natural verges soften the edge of a park walk. In paved
        // precincts the same centre line receives local flagstones.
        float border = edge - .047 * grain.x - .082 * patches;
        float w = .024 + .058 * park + sideAA;
        bool shop = side > 1.;
        if (!shop)
            fade *= 1. - smoothstep(-w, w, border);
        float rim = shop ? 0. : roadBand(border + .077, .072, sideAA);
        float join = paris ? 0. : max(roadJoint(q.y, 1.29, .006, aa.y), roadJoint(q.x, 1.29, .005, aa.x));
        vec3 trail = gravel ? vec3(.263, .218, .155) : vec3(.212, .201, .179);
        vec3 block =
            (paris ? vec3(.117, .112, .109) : vec3(.226, .217, .201)) * (1. - .53 * join - .17 * rim);
        base = mix(block, trail, gravel ? 1. : park) * (.94 + .38 * grit + .42 * patches) * aggregate;
        base *= 1. - park * (.16 * rim + .25 * smoothstep(-.08, .05, border));
        if ((lane.seed & 128u) != 0u) {
            float joint = roadJoint(q.y, .348, .016, aa.y);
            float nose = roadJoint(q.y - .036, .348, .016, aa.y);
            base *= 1. - .68 * joint + .37 * nose;
        }
    } else if (gravel || lane.radius < 1.6) {
        base = vec3(.176, .157, .127) * (.91 + .54 * grit + .36 * patches) * aggregate;
    } else {
        if (setts) {
            asphalt = vec3(.163, .156, .147) * (.95 + .41 * grit + .20 * patches) * aggregate;
            if (!hasDetailScans()) {
                float shift = .093 * mod(floor(q.y / .154), 2.);
                float seam = max(roadJoint(q.y, .154, .006, aa.y), roadJoint(q.x + shift, .186, .006, aa.x));
                asphalt *= 1. - .65 * seam;
            }
        }
        if (street && edge < -.28 && fine > 0. && !setts && arm.distanceM > 6.6 && scramble < .1) {
            float run = roadCycle(q.y + phase * 21., 32.);
            float cut = abs(q.x - (phase - .5) * 3.2 + .064 * grain.z) - .42;
            float cutEnd = abs(run) - 8.;
            float boundary = max(cut, cutEnd);
            float seam = roadBand(boundary, .017, cut > cutEnd ? aa.x : aa.y);
            float trench = 1. - smoothstep(-.019, .032, boundary);
            asphalt *= 1. - fine * (.43 * seam + .14 * trench) * smoothstep(.19, .49, phase);
            vec2 cover = vec2(q.x - (phase < .52 ? -1.09 : 1.09), roadCycle(q.y - 32. * phase, 32.));
            if (abs(cover.x) < .60 && abs(cover.y) < .60 && lane.inside > .60)
                asphalt = roadCover(asphalt, cover, aa, wear, iron);
        }
        base = asphalt;
        if (street && edge > -1.56) {
            vec3 sidewalk = edge > -sideAA
                                ? sidewalkFlags(lane, arm, center, curbAA, grain, grit, wear, aggregate)
                                : asphalt;
            vec3 choice = kerbSurface(asphalt, sidewalk, lane, arm, center, curbAA, ray, grit, wear, grain,
                                      facing, shade, iron);
            base = mix(choice, asphalt, scramble);
        }
        if (lane.radius >= 3. && edge < sideAA) {
            vec3 marked = markRoad(base, lane, arm, aa, halfWalk, wear, rubber);
            if (abs(oxford.y) < 19.5 && abs(oxford.x) < 11.7) {
                float fade = 1. - smoothstep(17.68, 19.5, abs(oxford.y));
                marked = mix(marked, oxfordCrossing(base, oxford, aa, wear), fade);
            }
            float obscured = smoothstep(.01, 1.4, dot(facing, facing));
            base = mix(marked, base, max(scramble, obscured));
        }
    }
    if (scramble > 0.) {
        base = scrambleAsphalt(base, crossing, .5 * footprint, grit);
        float paint = clamp(.79 + .85 * grit + .42 * patches - .129 * rubber, .27, .98);
        base = mix(base, vec3(.715, .697, .63), stripes.x * paint);
        base = mix(base, vec3(.68, .412, .039) * (.96 + .74 * grit), stripes.y);
    }

    float puddles = smoothstep(-.09, .23, patches + .08 - .11 * rubber + .38 * (.81 - rough)) * wet;
    base *= 1. - wet * mix(.21, .41, road);
    vec3 value = light * base * (1. - .67 * shade);
    vec3 n = normalize(vec3(micro.x + facing.x, 1., micro.y + facing.y));
    float grazing = 1. - clamp(-dot(ray, n), 0., 1.);
    float glaze = grazing * grazing * grazing * grazing;
    vec3 spec = reflect(ray, n);
    value += skylight() * (.008 + wet * (.045 + .19 * glaze) + puddles * .68 * glaze) * (.75 + .41 * grit);
    value += beamLight(0.) * (.016 + .57 * wet + .18 * iron) *
             pow(max(0., dot(spec, beamDirection())), mix(38., 124., puddles));
    if (wet > .01 && dist < 380. && footprint < 1.6) {
        float sheen = wet * (.17 + .68 * puddles) * (.084 + .84 * glaze);
        gloss = clamp(wet * (.135 + .66 * puddles) * (.35 + .78 * glaze) * fade, .0, .73);
        vec3 haze =
            skylight() * mix(vec3(.55, .55, .6), vec3(1.28, 1.16, 1.), smoothstep(.22, .91, frame.weather.x));
        vec3 image = reflectedBlock(haze, mt, .04, spec, footprint + .04, 1. - smoothstep(100., 380., dist));
        value = mix(value, image, sheen * (1. - smoothstep(.41, 1.6, footprint)));
    }
    value += vec3(.008, .004, .002) * night * road;
    return mix(coarse, value, fade);
}
#endif
