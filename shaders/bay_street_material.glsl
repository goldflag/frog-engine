#ifndef FROG_BAY_STREET_MATERIAL
#define FROG_BAY_STREET_MATERIAL
#include "bay_streets.glsl"
#include "bay_street_names.glsl"

#include "road_tools.glsl"
#include "bay_street_ferry.glsl"

vec3 sfPaint(vec3 asphalt, BayLane lane, vec2 aa, float wear, float tyre) {
    float phase = lane.along;
    float x = lane.across;
    float across = abs(x);
    float radius = lane.radius;
    float d = lane.approach;
    float width = min(.09, aa.x);
    float w = smoothstep(4.62 - aa.y, 4.68 + aa.y, d) * smoothstep(-.21, 0., lane.inside);
    float white = 0., yellow = 0.;
    if (lane.kind >= sfTertiary && lane.kind <= sfMotorway) {
        float dash = roadJoint(phase, 12., 1.54, aa.y);
        if (!lane.oneWay)
            yellow = roadBand(across - .122, .053, aa.x);
        else
            white = roadBand(x, .064, aa.x) * dash;
        if (!lane.oneWay && lane.kind >= sfSecondary)
            white = max(white, roadBand(across - .5 * radius, .057, aa.x) * dash);
        if (lane.kind >= sfTrunk)
            white = max(white, roadBand(across - radius + .41, .062, aa.x));
        if (lane.kind == sfTertiary) {
            // Small parking-space end marks stop before the daylighted curb.
            float edge = across - 2.67;
            float ticks = roadJoint(phase, 6.144, .055, aa.y) * roadBand(edge - .32, .37, aa.x);
            float ends = roadJoint(phase, 6.144, .38, aa.y) * roadBand(edge, .047, aa.x);
            white = max(ticks, ends) * smoothstep(9.5, 10.1, d);
        }
    }
    white *= w;
    yellow *= w;
    if (sfUrban(lane.kind) && d > -.9 && d < 6.) {
        // Continental ladders on the larger streets, paired white lines
        // on some residential roads. Their ends meet the sidewalk ramps.
        float extent = roadBand(x, radius - .51, aa.x);
        float zebra = roadJoint(x, .96, .254, aa.x) * roadBand(d - 2.15, 1.45, aa.y);
        float paired = roadBand(abs(d - 2.15) - 1.38, .084, aa.y);
        float crossing = lane.kind == sfMinor && lane.seed < .54 ? paired : zebra;
        float approach = smoothstep(-width, width, lane.inbound);
        float stop = roadBand(d - 4.58, .157, aa.y) * approach * roadBand(x, radius - .45, aa.x);
        white = max(white, max(extent * crossing, stop));
    }
    float pigment = clamp(.79 + .64 * wear - .11 * tyre, .12, .98);
    asphalt = mix(asphalt, vec3(.69, .398, .048), yellow * pigment);
    return mix(asphalt, vec3(.638, .630, .589), white * pigment);
}

// The five garage openings on the Queen Anne row in front of Alamo
// Square. Same chart as bay::steiner() and PaintedFront::build(). Measure
// along the frontage so each apron falls square to its own threshold.
float sfSteinerGarage(vec2 p, BayLane lane) {
    if (p.y < 1847. || p.y > 1890. || p.x < 0. || p.x > 19. || lane.outward.x < .92)
        return 100.;
    float t = dot(p - vec2(12.407, 1850.182), vec2(.157, .98760));
    float first = min(abs(t), abs(t - 13.705));
    float last = min(abs(t - 28.122), abs(t - 35.166));
    return min(min(first, last), abs(t - 20.797));
}

// Sidewalk squares, relief joints, service covers and the warning panel on
// the lowered part of a corner. The noise is sampled in chart coordinates,
// so concrete aggregate is continuous across the bisector of a corner.
vec3 sfSidewalk(vec3 concrete, BayLane lane, vec2 aa, float weathering, float grit, float garage,
                inout float iron) {
    vec2 st = vec2(lane.edge - .193, lane.along);
    vec2 cell = floor(st / 1.20);
    vec2 uv = st - (cell + .5) * 1.20;
    float tint = hash12(cell + lane.seed * 193.);
    float fine = 1. - smoothstep(.11, .51, max(aa.x, aa.y));
    float panel = .921 + .16 * tint;
    float age = hash12(floor(vec2(cell.y, cell.x * .5) / 3.) + 25.);
    vec3 slab = mix(vec3(.247, .239, .224), vec3(.317, .301, .269), age);
    slab *= mix(1., panel, fine) * concrete;
    float vertical = roadJoint(st.x, 1.20, .007, aa.x);
    float horizontal = roadJoint(st.y, 1.20, .007, aa.y);
    float score = max(horizontal, vertical);
    float border = max(roadJoint(st.x, 1.20, .038, aa.x), roadJoint(st.y, 1.20, .038, aa.y));
    float bevel = max(roadJoint(st.x - .011, 1.20, .004, aa.x), roadJoint(st.y - .011, 1.20, .004, aa.y));
    float expansion = roadJoint(st.y, 4.8, .011, aa.y);
    slab *= 1. - .072 * border - .54 * score + .21 * bevel - .23 * expansion;
    slab *= 1. - .16 * smoothstep(.08, .34, weathering + .037 * grit);
    // Shrinkage fractures run between joints on a minority of the flags.
    if ((tint < .067 || tint > .951) && max(aa.x, aa.y) < .061) {
        vec2 at = tint < .067 ? uv : uv.yx;
        float w = max(aa.x, aa.y);
        float cut = at.x + at.y * (age - .50) + .29 * (age - .61) + .096 * weathering + .012 * grit;
        float breakLine = roadBand(cut, .0037, w);
        float fork =
            roadBand(cut + .54 * (at.y - age + .50), .0022, w) * smoothstep(-.05, .024, at.y - age + .5);
        float rim = roadBand(cut - .006, .002, w);
        slab *= max(.15, 1. - (.62 * breakLine + .11 * roadBand(cut, .017, w) + .33 * fork - .19 * rim) *
                                  (1. - smoothstep(.012, .061, w)));
    }
    if (cell.x >= 3.) {
        // Separate the public walk from paved townhouse setbacks at a
        // continuous expansion joint, retaining the garage thresholds.
        float lot = hash12(vec2(lane.seed * 37., floor(cell.y / 6.)));
        slab *= mix(1., .812 + .178 * lot, fine);
        slab *= 1. - .39 * roadBand(st.x - 3.60, .012, aa.x);
    }
    if (garage < 2.6) {
        float radius = 1.56 + .44 * (1. - smoothstep(0., 1.58, lane.edge));
        float cut = roadBand(garage, radius, aa.y);
        float channel = roadBand(garage - radius, .014, aa.y);
        float wheel = roadBand(garage - .798, .138, aa.y);
        vec3 drive = vec3(.296, .289, .264) * concrete * (1. - .09 * wheel - .24 * horizontal);
        slab = mix(slab, drive, cut) * (1. - .49 * channel);
    }
    float service = mod(cell.y + floor(lane.seed * 8.), 8.);
    if (fine > 0. && cell.x == 0. && service == 0. && garage > 20.) {
        // Flush water meter box with a narrow dark steel lip.
        vec2 q = uv - vec2(-.018, .15);
        float fits = step(.39, min(lane.room.x - q.y, lane.room.y + q.y));
        float cut = fits * roadBox(q, vec2(.187, .284), aa);
        float cover = fits * roadBox(q, vec2(.167, .263), aa);
        float handle = roadBox(q - vec2(.0, .183), vec2(.041, .009), aa);
        float pattern = max(roadJoint(q.x, .042, .005, aa.x), roadJoint(q.y, .042, .005, aa.y));
        vec3 steel = vec3(.075, .068, .055) * (.79 + .23 * pattern + .27 * grit - .65 * handle);
        slab = mix(slab * (1. - .73 * cut), steel, cover);
        iron = max(iron, cover);
    }
    if (lane.approach > 0. && lane.approach < 4.73 && st.x < 2.01 && fine > 0.) {
        // SF Public Works plan CR-1. A diagonal grooved border follows the
        // flare. Each sidewalk ramp carries the name of the street it faces.
        float width = max(aa.x, aa.y);
        float crosswalk = lane.approach - 2.15;
        float outside = max(st.x - 1.42, (st.x + abs(crosswalk) - 2.03) * .7071);
        float ramp = 1. - smoothstep(.3048 - width, .3048 + width, outside);
        float borderGroove =
            roadBand(outside - .1524, .1524, width) * (roadJoint(outside - .0127, .0254, .0032, width) -
                                                     .39 * roadJoint(outside - .017, .0254, .0018, width));
        float sides = roadBand(abs(crosswalk) - .61, .006, aa.y) * (1. - smoothstep(-width, width, outside));
        vec3 flare = vec3(.300, .287, .263) * concrete *
                     (1. - .41 * sides - .04 * smoothstep(.57, .74, abs(crosswalk)));
        slab = mix(slab, flare, ramp * fine) * (1. - .43 * borderGroove * fine);
        if (st.x < .91 && abs(crosswalk) < .83) {
            vec2 q = vec2(abs(lane.across) - lane.radius - .57, crosswalk);
            float pad = roadBox(q, vec2(.305, .61), aa);
            vec2 stud = fract(q / .059 + .5) * .059 - .0295;
            float domes = roadBand(length(stud), .012, width);
            float tilt = clamp(stud.y * 110., -1., 1.) * (1. - smoothstep(.005, .023, width));
            vec3 yellow =
                vec3(.56, .315, .045) * mix(vec3(1.), concrete, .47) * (1. + domes * (.56 * tilt - .12));
            yellow *= 1. - .41 * roadBand(crosswalk, .0028, aa.y) - .19 * smoothstep(.21, .32, abs(q.x));
            slab *= 1. - .48 * roadBox(q, vec2(.313, .619), aa);
            slab = mix(slab, yellow, pad);
        }
        // The city detail calls for four-inch uppercase letters pressed
        // into the outer flare. Unmatched streets have no inscription.
        vec2 at = vec2(lane.reading * (lane.approach - 3.47), lane.edge - .348);
        if (width < .035 && abs(at.x) < .52 && abs(at.y) < .071) {
            vec2 mark = bayInscription(lane.id, at, vec2(.52, .071), 2. * width, true);
            slab *= 1. - (.426 + .18 * weathering + .27 * grit) * mark.x + .31 * mark.y;
        }
    }
    return slab;
}

// Fallen leaves collect under the lip and by drain inlets. The tiny
// shadows, veins and blades use a stable curb-space distribution.
vec3 sfLitter(vec3 base, vec2 q, vec2 aa, float debris) {
    float pixel = max(aa.x, aa.y);
    if (pixel >= .045 || q.x < -.42 || q.x > .02)
        return base;
    vec2 cell = floor(q / .115);
    float r = hash12(cell);
    float r2 = hash12(cell + vec2(97., 53.));
    float cover = smoothstep(.48, .58, r + debris - .53 * abs(q.x));
    if (cover <= 0.)
        return base;
    vec2 d = fract(q / .115) - .5 - (vec2(r, r2) - .5) * .28;
    vec2 direction = normalize(vec2(.38 - abs(r - .6), r2 - .45) + .0001);
    vec2 leaf = vec2(dot(d, direction), dot(d, vec2(-direction.y, direction.x))) * .115;
    float f = leaf.x / (.014 + .019 * r);
    float vein = leaf.y + .003 * (.5 - f * f);
    float w = abs(vein) - (.005 + .007 * r2) * (1. - f * f);
    float ink = 1. - smoothstep(-pixel, pixel, w);
    float shade = 1. - smoothstep(-pixel, pixel + .004, w - .0015);
    float stripe = roadBand(vein, .0012, pixel);
    vec3 fall = mix(vec3(.080, .047, .017), vec3(.390, .244, .071), r2);
    fall *= 1. - .23 * stripe + .19 * sign(vein) - .12 * abs(f);
    cover *= (1. - smoothstep(.009, .045, pixel));
    return mix(base * (1. - .36 * shade * cover), fall, ink * cover);
}

// Replace the blurred ortho only where the catalog supplies a mapped road.
// All materials share one lighting pass. Relief under the lip is analytic,
// so a street crossing a terrain tile never creates a crack in the mesh.
void bayStreetLight(inout vec3 result, inout float road, out vec3 lampGain, out float gloss, vec2 p, vec2 dx,
                    vec2 dy, vec3 n, vec3 ray, float dist, float footprint, vec3 sky, vec3 sun, float beam,
                    float ao, float wet, float contact) {
    gloss = 0.;
    lampGain = vec3(1.);
    if (atlas.geometry.y == 0u || dist >= 1280. || footprint >= 12.)
        return;
    BayLane lane = bayLane(p);
    float edge = lane.edge;
    vec2 ferry = sfFerryChart(p);
    float plaza = sfFerryCoverage(ferry);
    if (edge > 9.80 && plaza <= 0.)
        return;
    bool street = sfUrban(lane.kind);
    bool track = lane.kind >= sfRail;
    bool trail = lane.kind == sfTrack;
    float span = sfWalk(lane.kind);
    if (street && edge > span - .58) {
        // A garage apron can run past the public sidewalk to the front
        // steps. Test the footprint field outward to preserve park lawns.
        vec2 st = (p + lane.outward * 4.25) / baySpan + .5;
        float block = max(contact, textureLod(sampler2D(groundMask, bayLinear), st, 0.).b);
        span += 5.4 * smoothstep(.018, .092, block);
    }
    float area = max(plaza, 1. - smoothstep(span - .38, span + .25, edge));
    float weight = area * (1. - smoothstep(370., 1280., dist)) * (1. - smoothstep(2.6, 12., footprint));
    if (weight <= 0.)
        return;
    vec2 across = vec2(-lane.axis.y, lane.axis.x);
    vec2 aa = vec2(roadAA(across, dx, dy), roadAA(lane.axis, dx, dy));
    vec2 quayAA = vec2(0.);
    float crossing = 0., bed = -1e4;
    if (plaza > 0.) {
        quayAA = vec2(roadAA(sfQuay, dx, dy), roadAA(sfInland, dx, dy));
        crossing = sfFerryCross(ferry, quayAA);
        if (ferry.y > 88.)
            bed = sfFerryBed(ferry);
    }
    float sideAA = max(aa.x * .64, roadAA(lane.outward, dx, dy));
    float roadway = 1. - smoothstep(-sideAA, sideAA, edge);
    float small = 1. - smoothstep(.040, .34, footprint);
    float detail = 1. - smoothstep(.17, 1.65, footprint);
    float lod = log2(max(.001, footprint) * 256.);
    vec3 coarse = textureLod(rockMap, p * .023, max(0., lod - 4.45)).rgb - .5;
    vec3 dapple = textureLod(rockMap, p * .214, max(0., lod - 1.23)).rgb - .5;
    vec3 sand = textureLod(rockMap, p * 1.68, max(0., lod + 1.6)).rgb - .5;
    float stains = coarse.x + .38 * coarse.y;
    float grit = (.48 * dapple.x + .37 * dapple.y + .62 * sand.x + .38 * sand.z) * detail;
    float wear = clamp(.38 * stains + .72 * dapple.y + grit, -.85, .63);
    vec3 aggregate = vec3(1.);
    vec2 micro = (dapple.yz * .033 + sand.yz * .052) * small;
    float roughness = .8;
    if (footprint < .027) {
        vec3 grain = textureLod(rockMap, p * 4.6, max(0., lod + 3.2)).rgb - .5;
        float pits = smoothstep(.316, .475, grain.z);
        float near = 1. - smoothstep(.005, .027, footprint);
        grit += (.47 * grain.x + .52 * grain.y - .55 * pits) * near;
        micro += .072 * grain.yz * near;
    }
    if (hasScans() && small > 0. && !track && !trail) {
        // The concrete scan contains 6 x 6 panels. Align its real joints
        // with the measured sidewalk grid. Asphalt stays in world space.
        bool quay = plaza > 0. && (!street || edge > .21);
        bool slab = (edge > -.50 && street) || quay;
        vec2 coords = slab ? (quay ? ferry : vec2(edge - .193, lane.along)) / 7.20 : p / 2.58;
        int scanType = slab ? concreteScan : asphaltScan;
        float metres = slab ? 7.2 : 2.58;
        if (quay && ferry.y > 86.) {
            // The scanned sidewalk has square seams. Keep them out of
            // the finer clay courses and the beds around Market Street.
            scanType = bed > 0. ? grassScan : graniteScan;
            metres = bed > 0. ? 2.1 : 3.6;
            coords = ferry / metres;
        }
        SurfaceScan scan = detailScan(scanType, coords, footprint / metres);
        float tint = dot(scan.color, vec3(.23, .67, .10));
        vec3 pigment = clamp(mix(vec3(tint), scan.color, .31), .24, 1.91);
        float amount = scanType == graniteScan ? .235 : slab ? .66 : .52;
        aggregate = mix(aggregate, pigment, amount * small);
        vec2 relief = slab ? lane.outward * scan.slope.x + lane.axis * scan.slope.y : scan.slope;
        if (quay)
            relief = sfQuay * scan.slope.x + sfInland * scan.slope.y;
        micro += relief * .126 * small;
        roughness = mix(.80, scan.rough, small);
        wear = clamp(wear + .22 * (scan.color.g - 1.), -.87, .67);
    }
    vec3 concrete = aggregate * max(.50, 1. + .14 * stains + .35 * grit);
    float x = lane.across;
    float t = lane.along;
    float offset = abs(x);
    float radius = lane.radius;
    float centre = lane.oneWay ? radius * .47 : min(1.38, radius * .35);
    float wheel = abs(abs(offset - centre) - .77);
    if (!lane.oneWay && lane.kind >= sfSecondary)
        wheel = abs(abs(abs(offset - .5 * radius) - .25 * radius) - .77);
    float tyre = (1. - smoothstep(.08, .44, wheel)) * detail * smoothstep(-1., 5., lane.approach);
    float strip = 1. - smoothstep(.05, .82, abs(offset - (radius - 1.18)));
    float tar = .105 * tyre + .064 * strip * detail;
    float iron = 0.;
    vec3 asphalt = mix(vec3(.096, .100, .108), vec3(.151, .146, .137), .52 + .52 * stains);
    asphalt *= aggregate * max(.38, 1. + .23 * stains + .38 * grit - tar);
    if (trail)
        asphalt = vec3(.178, .148, .109) * (1. + .44 * stains + grit);
    if (track) {
        float sleepers = roadJoint(t, .66667, .119, aa.y);
        float rail = roadBand(offset - .718, .055, aa.x);
        float rim = roadBand(offset - .726, .021, aa.x);
        asphalt = mix(vec3(.119, .101, .088), vec3(.051, .039, .031), sleepers) * (1. + .25 * stains + grit);
        asphalt = mix(asphalt, vec3(.123, .113, .103) * (.86 + .29 * grit) + .28 * rim, rail);
        iron = rail;
    } else if (!trail && roadway > 0.) {
        // Narrow trench repairs and sealant. Distort the asphalt cuts,
        // never the registered lane centres or curb profiles.
        if (detail > 0. && street && lane.approach > 3.6) {
            float period = roadCycle(t + 7. + lane.seed * 13., 32.);
            float trench = x - .66 - .78 * lane.seed + .083 * stains + .031 * dapple.x;
            float repair = roadBand(trench, .46, aa.x) * roadBand(period, 8.4, aa.y);
            float joint = roadBand(abs(trench) - .46, .016, aa.x) * roadBand(period, 8.4, aa.y);
            float seal = roadBand(period - 12., .29, aa.y) * smoothstep(-.37, .55, stains + .31 * dapple.x);
            vec2 patchSize = vec2(offset - radius + 1.38, roadCycle(t + 2.3, 6.144));
            float oil = (1. - smoothstep(.19, .47,
                                         length(patchSize * vec2(1., .74)) - .23 * stains - .12 * dapple.x)) *
                        smoothstep(-.10, .34, dapple.x + stains);
            asphalt *= 1. - detail * (.16 * repair + .32 * joint + .28 * seal + .43 * oil);
        }
        if (lane.kind >= sfMinor && lane.kind <= sfMotorway)
            asphalt = mix(sfPaint(asphalt, lane, aa, wear, tyre), asphalt, crossing);
        if (street && footprint < .53) {
            vec2 cover = vec2(x - (lane.seed < .50 ? -.81 : 1.05), roadCycle(t + lane.seed * 31., 32.));
            // Test the centre, never individual fragments. Move a lid a
            // short distance if it would be cut in half by the stop bar.
            vec2 freeSpace = lane.room + vec2(-cover.y, cover.y);
            if (min(freeSpace.x, freeSpace.y) > -4.5) {
                if (freeSpace.x < .87)
                    cover.y += freeSpace.x - .87;
                else if (freeSpace.y < .87)
                    cover.y -= freeSpace.y - .87;
                if (lane.room.x + lane.room.y > 1.6 && abs(cover.x) < .57 && abs(cover.y) < .57)
                    asphalt = roadCover(asphalt, cover, aa, grit, iron);
            }
        }
    }
    vec3 surface = asphalt;
    float occlusion = 1.;
    float shade = 1.;
    float rut = 0.;
    float wall = 0.;
    vec3 normal = normalize(n + vec3(micro.x, 0., micro.y));
    if (street) {
        float garage = sfSteinerGarage(p, lane);
        vec3 sidewalk = edge > -sideAA
                            ? sfSidewalk(concrete, lane, vec2(sideAA, aa.y), stains, grit, garage, iron)
                            : asphalt;
        sidewalk *= 1. - .22 * smoothstep(.06, .23, contact);
        float ramp = 1. - smoothstep(.61, 2.03, abs(lane.approach - 2.15));
        ramp = max(max(crossing, ramp), 1. - smoothstep(1.44, 2.11, garage));
        float lift = .115 * (1. - .93 * ramp);
        float face = min(.254, lift * max(0., dot(ray.xz, lane.outward)) / max(.14, abs(dot(ray, n))));
        float shown = edge + face;
        float lip = roadBand(edge - .095, .095, sideAA);
        float channel = roadBand(shown + .237, .237, sideAA);
        float gap = roadBand(shown + .482 + .017 * dapple.x, .015, sideAA);
        float joint = roadJoint(t, 2.4, .009, aa.y) * (1. - .67 * ramp);
        float light = roadBand(edge - .024, .015, sideAA);
        wall = roadBand(edge + .5 * face, .5 * face, sideAA);
        rut = (1. - smoothstep(.029, .31, abs(shown))) * (.81 + .37 * stains);
        float stained = smoothstep(-.18, .43, stains + .62 * dapple.x + .26 * sand.x);
        vec3 gutter = vec3(.201, .190, .167) * concrete * (1. - .32 * stained - .43 * joint - .25 * rut);
        vec2 drain = vec2(shown + .248, lane.approach - 5.51);
        if (lane.inbound > 0. && abs(drain.x) < .39 && abs(drain.y) < .65 && footprint < .5)
            gutter = roadDrain(gutter, drain, vec2(sideAA, aa.y), wear, iron);
        gutter = sfLitter(gutter, vec2(shown, t), vec2(sideAA, aa.y), .44 * stains + .25 * dapple.x - .19);
        float red = roadBand(lane.approach - 6.65 + .017 * grit, 3.05, aa.y) * step(.0, lane.inbound);
        vec3 curb =
            mix(vec3(.298, .279, .243), vec3(.46, .042, .025), red * clamp(.89 + wear * .43, .12, 1.));
        curb *= concrete * (1. - .51 * joint + .31 * light);
        vec3 streetColor = mix(asphalt, gutter, channel) * (1. - .64 * gap);
        surface = mix(sidewalk, streetColor, roadway);
        surface = mix(surface, curb, max(lip * (1. - .73 * ramp), wall));
        float castSize =
            min(.58, lift * max(0., dot(lane.outward, frame.sun.xz)) / max(.11, dot(n, frame.sun.xyz)));
        shade = mix(1., .12, roadBand(shown + castSize * .5, castSize * .5, sideAA));
        occlusion = (1. - .29 * rut) * (1. - .21 * wall);
        normal = normalize(normal - vec3(lane.outward.x, -.025, lane.outward.y) * wall * 2.7);
    } else {
        surface *= 1. - smoothstep(-.41, .37, edge) * .25;
    }

    if (plaza > 0.) {
        sfFerryPaving(surface, roadway, iron, lane, ferry, quayAA, plaza / area, concrete, wear, grit, detail,
                      crossing, bed);
    }
    // Wetting darkens porous areas. Reflected sky and local screen-space
    // reflections pool in the gutter or between the wheel tracks.
    float puddle =
        smoothstep(.018, .43, stains + .19 * dapple.x + .25 * rut - .08 * tyre + .38 * (.80 - roughness));
    float film = wet * clamp(.16 + .32 * roadway + .51 * puddle + .24 * rut - .54 * wall, .03, 1.);
    float grazing = pow(1. - clamp(abs(dot(n, ray)), 0., 1.), 4.);
    float glossWeight = film * (.34 + .66 * grazing) * (.42 + .45 * puddle + .25 * iron);
    gloss = weight * clamp(glossWeight, 0., .78);
    surface *= 1. - wet * (.18 + .21 * roadway + .13 * puddle);
    vec3 value =
        surface * (sky * ao * occlusion + sun * (max(0., dot(normal, frame.sun.xyz)) * beam * shade));
    value += sky * occlusion * (.008 + .012 * grazing + film * (.061 + .56 * grazing)) * (.85 + .29 * grit);
    vec3 specular = reflect(ray, normalize(mix(normal, n, .46 * puddle)));
    float spec = pow(max(0., dot(frame.sun.xyz, specular)), mix(28., 126., film));
    value += sun * spec * (.018 + .43 * film + .07 * iron) * beam * shade;
    result = mix(result, value, weight);
    road = mix(road, roadway, weight);
    lampGain = mix(lampGain, clamp(surface * 7.8, .15, 2.4) * occlusion, weight * .82);
}
#endif
