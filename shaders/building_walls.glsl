#ifndef FROG_BUILDING_WALLS
#define FROG_BUILDING_WALLS
#include "room_atlas.glsl"

// A digitized colour name or an RGB swatch can be fully saturated. Keep
// the supplied hue, but bound reflectance to weathered architectural paint.
// These limits apply to city volumes only, never marks or signal lights.
vec3 wallPigment(vec3 p, uint finish) {
    float high = max(p.r, max(p.g, p.b)), low = min(p.r, min(p.g, p.b));
    float luma = dot(p, vec3(.2126, .7152, .0722));
    float limit = finish == brickWall || finish == renderWall ? .217 : .166;
    // Keep full-strength stock brick and ochre. Reserve a narrower
    // gamut for very saturated map tags such as pure red or royal blue.
    float chroma = min(1., limit / max(.001, high - low));
    chroma *= 1. - .33 * smoothstep(.35, .82, high - low);
    vec3 neutral = vec3(clamp(luma, .091, .49));
    return clamp(mix(neutral, p, chroma), .024, .71);
}

// Upper floors see sky over the neighbour opposite. The same half-metre
// height field used by reflections provides this local horizon even for
// off-screen buildings. Filter the angle, not the heights at the kerb.
float obstruction(vec2 mt, float agl, float range) {
    uint slot = vectorPage(mt);
    if (slot == missingPage) return 0.;
    vec2 p = fract(mt) * 512. - .5;
    ivec2 a = ivec2(floor(p));
    vec4 heights = .5 * vec4(surfaceSample(slot, a) >> 21u,
                              surfaceSample(slot, a + ivec2(1, 0)) >> 21u,
                              surfaceSample(slot, a + ivec2(0, 1)) >> 21u,
                              surfaceSample(slot, a + ivec2(1)) >> 21u);
    vec4 d = max(heights - agl, vec4(0.));
    vec4 blocked = d * inversesqrt(d * d + range * range);
    vec2 t = fract(p);
    vec2 row = mix(blocked.xz, blocked.yw, t.x);
    return mix(row.x, row.y, t.y);
}
float streetSky(vec3 n, float agl, float dist) {
    if (frame.site.w != 4. || dist > 2300.) return 1.;
    vec2 offset = (origin.xz - frame.site.xy) / vec2(frame.site.z, 6371000.);
    vec2 mt = mercatorOffset(offset) * 2.;
    float pitch = mapPitch();
    float nearM = max(7., pitch * 2.6);
    vec2 stepMT = n.xz / (512. * pitch);
    float close = obstruction(mt + nearM * stepMT, agl, nearM);
    float across = obstruction(mt + 24. * stepMT, agl, 24.);
    return 1. - (.23 * close + .295 * across) * (1. - smoothstep(1400., 2300., dist));
}

vec3 wallScan(vec3 paint, uint finish, vec2 st, vec2 seed, float px, vec3 n, vec3 sun, float pane,
              inout float rough, inout float direct) {
    if (px >= .57 || pane > .997) return paint;
    float fade = (1. - pane) * (1. - smoothstep(.078, .57, px));
    bool brick = finish == brickWall;
    if (hasScans() && finish != metalWall && finish != sidingWall) {
        bool stone = finish == stoneWall;
        bool plaster = hasDetailScans() && finish == renderWall;
        bool formwork = hasDetailScans() && finish == concreteWall;
        float repeatM = brick ? 2.18 : stone ? 3.45 : plaster ? 2. : formwork ? 1.5 : 5.81;
        int material = brick ? brickScan : stone ? stoneScan : plaster ? plasterScan :
                       formwork ? formworkScan : concreteScan;
        vec2 course = vec2(st.x, -st.y) / repeatM + seed;
        SurfaceScan s = detailScan(material, course, px/repeatM);
        float amount = fade * (brick ? .79 : stone ? .66 : plaster ? .83 : finish == concreteWall ? .55 : .29);
        vec3 relief = vec3(-n.z, 0., n.x) * s.slope.x + vec3(0., s.slope.y, 0.);
        direct = mix(direct, max(0., dot(normalize(n + relief), sun)), amount);
        rough = mix(rough, s.rough, amount);
        paint *= mix(vec3(1.), s.color, amount);
    } else if (brick) {
        vec2 b = st * vec2(4.38, 13.4);
        b.x += fract(floor(b.y) * .5);
        float face = box(fract(b) - .5, vec2(.472, .445), clamp(px * vec2(2., 5.), .01, .44));
        paint *= 1. + fade * mix(-.29, .035, face);
    } else if (finish == sidingWall) {
        paint *= 1. - .28 * foldedJoint(st.y, .169, .013, px);
    } else if (finish == metalWall) {
        paint *= 1. - .31 * foldedJoint(st.x, .94, .018, px);
    }
    return paint;
}

vec3 gableFinish(vec3 wall, uint code, uint seed, vec3 st, float px, uint clear) {
    if (px >= 1.8) return wall;
    float height = min(3., st.z * .42);
    float lip = height * (1. - abs(st.x) / max(.1, st.z)) - st.y;
    float aa = .012 + px * .6;
    float detail = 1. - smoothstep(.31, 1.8, px);
    bool timber = finishOf(code) == sidingWall || districtOf(code) == alpineCity;
    float grain = lattice(st.xy * vec2(.531, 4.6) + float(seed & 255u)).x;
    if (timber)
        wall *= 1. + .34 * grain * detail - .39 * foldedJoint(st.y, .187, .019, px);
    wall *= 1. - detail * (.31 * band(st.y, .112, aa) + .47 * band(lip - .17, .207, aa + .081));
    vec3 trim = timber ? wall * 1.34 : vec3(.403, .37, .312);
    wall = mix(wall, trim, detail * band(lip, .101, aa));
    if (clear != 0u && height > 1.69) {
        vec2 p = st.xy - vec2(0., height * .424);
        float frame = box(p, vec2(.473, .447), vec2(aa));
        float glass = box(p, vec2(.384, .361), vec2(aa));
        float bars = max(band(p.x, .022, aa), band(p.y, .028, aa));
        vec3 attic = mix(vec3(.39, .361, .314), vec3(.037, .049, .059), glass * (1. - .83 * bars));
        wall = mix(wall, attic, detail * frame);
    }
    return wall;
}

// The physical mullions in facade_details.cpp set the width of a bay.
// Within it choose an insulated glass unit, ribbon over opaque concrete,
// vertical stone fins, bronze mullions or an expressed steel frame.
const uint unitized = 0u, ribbon = 1u, fins = 2u, bronze = 3u, framed = 4u;
uint curtainType(uint city, uint seed) {
    uint model = (seed >> 20u) % 5u;
    if (city == japanCity && model == bronze && (seed & 4u) != 0u) return ribbon;
    if (city == yorkCity && model == ribbon && (seed & 4u) != 0u) return bronze;
    return model;
}
vec2 curtainOpening(uint city, uint seed) {
    uint model = curtainType(city, seed);
    if (model == unitized) return vec2(.481, .441);
    if (model == ribbon) return vec2(.473, .305);
    if (model == fins) return vec2(.354, .416);
    if (model == bronze) return vec2(.447, .371);
    return vec2(.456, .369);
}

vec3 curtainFrame(vec3 wall, uint model, uint seed, vec2 cell, vec2 q, vec2 aa,
                  vec2 opening, float px, float panel) {
    float fade = 1. - smoothstep(.29, 1.52, px);
    float edge = .5 - abs(q.x);
    float stripe = band(edge, .042, aa.x);
    float head = band(q.y - opening.y - .039, .036, aa.y);
    float slab = band(q.y + .444, .054, aa.y);
    float pier = band(edge, 2. * (.5 - opening.x), aa.x);
    float flute = band(q.x + opening.x + .053, .027, aa.x);
    float fin = mod(cell.x, 2. + float((seed >> 15u) & 3u)) == 0. ? 1. : 0.;
    bool pale = (seed & 1024u) != 0u;
    if (model == ribbon) {
        vec3 banding = pale ? vec3(.333, .33, .312) : vec3(.157, .163, .161);
        wall = mix(wall, banding, .69);
        wall *= 1. + fade * (-.61 * head - .28 * slab - .43 * flute);
    } else if (model == fins) {
        vec3 stone = pale ? vec3(.43, .405, .356) : vec3(.218, .226, .213);
        wall = mix(wall * .49, stone, mix(.58, pier, fade));
        // Deep reveals separate the windows behind continuous fins.
        wall *= 1. + fade * (.39 * stripe - .59 * flute - .29 * slab);
    } else if (model == bronze) {
        wall = mix(wall, vec3(.083, .068, .057), .81);
        wall *= 1. + fade * (.68 * stripe + .31 * slab - .33 * head);
    } else if (model == framed) {
        wall *= 1. + fade * ((.33 + .78 * fin) * stripe - .32 * head + .53 * slab - .48 * flute);
    } else {
        wall = mix(wall, vec3(.053, .076, .086), .47);
        wall *= 1. - .42 * stripe * fade;
    }
    return wall * (.88 + .23 * panel);
}

vec3 shutterColour(uint seed) {
    uint tint = (seed >> 13u) % 6u;
    if (tint == 0u || tint == 4u) return vec3(.04, .078, .053);
    if (tint == 1u || tint == 5u) return vec3(.133, .132, .092);
    return tint == 2u ? vec3(.043, .075, .075) : vec3(.085, .059, .041);
}

// Surface-scale cues keep reading after projecting balconies, awnings
// and window surrounds have dropped below their draw distance.
vec3 frontageDetail(vec3 wall, uint code, uint seed, vec2 q, vec2 aa, vec2 cell, vec2 opening,
                    vec2 st, float px, float dist, float atTop, bool first, bool glass) {
    uint city = districtOf(code);
    uint finish = finishOf(code);
    if (city == alpineCity && st.y < 0.) {
        float damp = lattice(st * vec2(.266, 1.04) + float(seed & 127u)).x;
        float course = foldedJoint(st.y, .371, .016, px);
        return wall * (1. + .32 * damp - .15 * course);
    }
    // Vary adjacent parcels along a merged frontage, never independently
    // floor by floor. Each drain and weather stain follows a real bay.
    float bays = (city == britishCity ? 2. : 4.) + float((seed >> 16u) & 3u);
    float id = floor(cell.x / bays);
    float panel = hash12(vec2(id, float(seed & 4095u)));
    if (glass) return curtainFrame(wall, curtainType(city, seed), seed, cell, q, aa, opening, px, panel);
    bool stock = finish == brickWall;
    float amount = stock ? .47 : city == parisCity ? .181 : .293;
    wall *= 1. + amount * (panel - .5) * (1. - smoothstep(1.2, 4., px));
    if (px >= 1.73) return city == yorkCity ? wall * .96 : wall;
    float detail = 1. - smoothstep(.27, 1.73, px);
    float line = 1. - smoothstep(.081, .62, px);
    float edge = .5 - abs(q.x);
    float stripe = band(edge, .037, aa.x);
    float ledge = band(q.y + .453, .042, aa.y);
    float course = band(q.y + .349, .019, aa.y);
    float pxPane = mod(cell.x, bays) + q.x + .5;
    float joint = min(pxPane, bays - pxPane);
    float pipe = band(joint, .025, aa.x);
    float trace = 1. - smoothstep(.0, .26, joint);
    float rain = lattice(st * vec2(.67, .092) + float(seed & 63u)).x;
    float shadow = 1. - smoothstep(.045, .67, max(0., atTop));
    wall *= 1. + detail * (.29 * rain - .19 * trace - .27 * shadow) - .56 * pipe * line;
    if (city == yorkCity) {
        bool stone = finish == stoneWall;
        float flute = band(q.x - .398, .023, aa.x);
        float pier = 1. - smoothstep(.16 - aa.x, .23 + aa.x, edge);
        float recessed = (1. - pier) * band(q.y + .416, .138, aa.y);
        // Vertical masonry piers continue through the recessed spandrel
        // of the next storey. A heavy cornice caps the old loft blocks.
        wall *= .96 + detail * (stone ? .33 * pier - .41 * flute - .45 * recessed :
                                         .23 * course - .36 * ledge - .24 * recessed);
        if (stone && atTop < 3.3) wall *= 1. + .24 * detail * stripe;
        if (stock) {
            float cornice = band(atTop - .32, .286, px * .54 + .012);
            float dentil = foldedJoint(st.x, .263, .061, px);
            wall = mix(wall, vec3(.117, .118, .106) * (1. - .68 * dentil), cornice * detail);
        }
    } else if (city == japanCity) {
        float tile = max(foldedJoint(st.x, .235, .008, px), foldedJoint(st.y, .118, .007, px));
        float edge = band(q.y + .388, .091, aa.y);
        if (finish == concreteWall || (finish == renderWall && (seed & 3u) == 0u))
            wall *= 1. - .235 * tile;
        if (finish == concreteWall || finish == renderWall) {
            wall *= 1. + detail * (.11 * edge - .38 * ledge - .27 * band(q.y - .361, .06, aa.y));
            wall *= 1. - .25 * line * foldedJoint(st.x, 1.46, .013, px);
        } else {
            wall *= 1. + detail * (.14 * stripe - .35 * course);
        }
    } else if (city == italyCity) {
        // Plaster repairs run down the wall below the limestone lintels.
        float wash = lattice(st * vec2(1.16, .257) + panel).x;
        float casing = band(abs(q.x) - opening.x - .049, .046, aa.x);
        float head = band(q.y - opening.y - .045, .041, aa.y);
        wall *= 1. + detail * (.39 * wash - .44 * ledge + .26 * course);
        wall = mix(wall, wall * .45 + vec3(.184, .173, .142), .51 * max(head, casing) * detail);
        if (!first && opening.x < .36 && seed % 4u != 0u) {
            float sides = band(abs(q.x) - .415, .068, aa.x);
            float height = band(q.y, opening.y + .02, aa.y);
            vec3 wood = shutterColour(seed) * (1. - .37 * foldedJoint(st.y, .074, .022, px));
            wall = mix(wall, wood, .91 * height * sides * detail);
        }
    } else if (city == alpineCity && finish == sidingWall) {
        float grain = lattice(st * vec2(.64, 5.73) + panel).x;
        float casing = band(abs(q.x) - opening.x - .026, .035, aa.x);
        if (first)
            wall = mix(wall, vec3(.52, .488, .424), .91);
        else
            wall *= 1. + detail * (.49 * grain - .52 * ledge - .23 * course);
        wall = mix(wall, vec3(.47, .392, .293), .54 * casing * detail);
    } else if (city == bayCity) {
        float pier = band(abs(q.x) - .382, .054, aa.x);
        vec3 moulding = mix(vec3(.62, .59, .51), vec3(.142, .17, .163), step(.71, panel));
        float arch = band(q.y - .358 - .084 * (1. - smoothstep(.0, .31, abs(q.x))), .018, aa.y);
        wall = mix(wall, moulding, .63 * detail * max(max(ledge, pier), arch));
        wall *= 1. - .36 * band(q.y - .372, .029, aa.y) * line;
    } else if (city == parisCity || city == britishCity) {
        float reveal = band(abs(q.x) - .34, .032, aa.x) * band(q.y, .349, aa.y);
        float lintel = band(q.y - .35, .043, aa.y) * band(q.x, min(.371,opening.x+.095), aa.x);
        float key = band(q.x, .047, aa.x) * band(q.y - .36, .071, aa.y);
        float brackets = band(abs(q.x) - .367, .038, aa.x) * band(atTop - .265, .201, px * .52 + .014);
        wall *= 1. + detail * (.32 * course - .37 * ledge - .29 * reveal + .32 * key - .48 * brackets);
        if (city == britishCity && stock) {
            vec3 cap = panel < .29 ? vec3(.152,.091,.062) : vec3(.551,.512,.428);
            if ((style.x & 0x09000000u)==0x09000000u && seed%3u==0u)
                cap = wall*1.14;
            float bed = foldedJoint((q.x - .23 * q.x * q.y) * 2.41, .112, .009, px);
            wall = mix(wall, cap * (1. - .53 * bed), .78 * max(key,lintel) * detail);
            if (first && (seed & 4u) != 0u && (style.x & 0x09000000u) != 0x09000000u)
                wall = mix(wall, vec3(.407, .372, .327), .78 * detail);
        } else {
            float grooves = foldedJoint(st.x, .129, .021, px) * band(edge, .103, aa.x);
            wall *= 1. + detail * (.12 * lintel + .16 * stripe) - .131 * line * grooves;
        }
    }
    return wall;
}

// Keep a fitted shop window on unmapped streets and behind the signs,
// entrances and awnings on known ones. Each suite shares a transom,
// joinery and one of a few plausible display depths.
void displayBay(vec2 p, vec2 size, vec2 side, uint city, uint seed, float suite, float room,
                float px, bool office, inout vec3 wall, inout float pane, inout vec3 inside) {
    float aa = .008 + .57 * px;
    float detail = 1. - smoothstep(.19, 1.13, px);
    bool period = city == parisCity || city == italyCity || city == britishCity || city == yorkCity;
    bool arch = period && !office && size.x > .73 && size.y > 1.23 &&
                (city == britishCity ? seed % 4u != 0u : (seed & 12u) == 4u);
    vec3 frame = suite < .33 ? vec3(.064, .041, .034) :
                 suite < .68 ? vec3(.035, .066, .061) : vec3(.041, .043, .044);
    if (office) frame = vec3(.107, .119, .129);
    float radius = size.x - .13;
    float head = size.y - (arch ? radius + .11 : .44 + .21 * suite);
    float gap = size.x - abs(p.x);
    float width = office ? .047 : .091;
    float post = 1. - smoothstep(width - aa, width + aa, gap);
    float foot = 1. - smoothstep(.132 - aa, .132 + aa, size.y + p.y);
    float crossbar = band(p.y - head, .048, aa);
    float bars = band(p.x, .021, aa);
    float masonry = 0.;
    if (arch) {
        // Stone spandrels between rounded heads and slender radiating
        // glazing bars above the spring line of each fanlight.
        float h = max(0., p.y - head);
        float d = length(vec2(p.x, h)) - radius;
        masonry = smoothstep(-aa, aa, d) * detail;
        float reveal = 1. - smoothstep(.0, .121 + aa, d);
        float key = band(p.x, .096, aa) * smoothstep(.37, .45, h);
        wall = mix(wall, wall * (1. + .34 * key - .51 * reveal), masonry);
        pane *= 1. - masonry;
        bars = max(bars, band(abs(p.x) - h, .027, aa) * smoothstep(.01, .07, h));
        post = band(d + .038, .043, aa);
    } else if (!office) {
        float mullion = band(abs(p.x) - .517, .029, aa);
        bars = mix(bars, mullion, step(.53, suite));
    }
    float trim = max(max(bars, crossbar), max(foot, post)) * detail * (1. - masonry);
    float aperture = box(p, size, vec2(aa));
    wall = mix(wall, frame, trim * aperture);
    pane *= 1. - trim;
    if (pane < .01 || px > .49) return;
    float near = 1. - smoothstep(.101, .49, px);
    vec2 back = uv.xy + side * (.81 + .97 * suite);
    vec3 light = mix(vec3(.813, .667, .506), vec3(.69, .729, .751), suite);
    if (!office && suite < .18) {
        vec2 blind = uv.xy + side * .215;
        float drop = 1.9 + 5.1 * suite;
        float shade = smoothstep(drop - aa, drop + aa, blind.y);
        float slat = foldedJoint(blind.y, .097, .018, px);
        inside += light * near * shade * (.29 - .16 * slat);
    } else if (!office && suite < .56) {
        float pitch = .417 + suite * .57;
        float shelf = foldedJoint(back.y, pitch, .038, px);
        float upright = foldedJoint(back.x, 1.17, .029, px);
        vec2 bay = back / vec2(.139 + .25 * suite, pitch);
        float height = hash12(floor(bay) + float(seed & 127u));
        float product = box(vec2(fract(bay.x) - .5, fract(bay.y) - .23 - .12 * height),
                            vec2(.401, .089 + .221 * height), vec2(.033 + px * 1.7));
        float display = .042 + .213 * product * height + .078 * shelf - .036 * upright;
        inside += light * near * display * (1. - smoothstep(1.71, 2.19, back.y));
    } else {
        float counter = 1. - smoothstep(.97 - aa, .97 + aa, back.y);
        float screen = foldedJoint(back.x, .971, .336, px) * band(back.y - 1.61, .517, aa);
        float ceiling = foldedJoint(back.x, 2.43, .117, px) * band(back.y - 2.56, .036, aa);
        inside += light * near * (.04 + .099 * counter + .231 * room * screen + .52 * ceiling);
    }
}

// Keep tenant occupancy and colour in city_light.glsl. Near a lit room,
// intercept the ray at its ceiling, a partition or a bank of desks. Use
// continuous frontage coordinates so the furniture spans mullions.
float roomTransmission(vec2 pos, vec2 size, vec2 side, float sill, float px, bool office,
                       float level, float suite, float fabric) {
    float detail = 1. - smoothstep(.14, .74, px);
    float fine = 1. - smoothstep(.061, .32, px);
    float blur = .016 + px * .61;
    float span = 3.72 + 1.81 * level;
    float depth = (size.y - pos.y) / max(.073, side.y);
    float ceiling = smoothstep(.02, .16, side.y) * (1. - smoothstep(span - .16, span, depth));
    float h = pos.y + size.y;
    vec2 back = vec2(uv.x, h) + side * span;
    float wall = .317 + .316 * smoothstep(.1, 1.74, back.y) + .292 * suite;
    float beam = foldedJoint(back.x + level, office ? 6.1 : 4.3, .31, px);
    wall *= 1. - .74 * beam;
    float overhead = .397 + .257 * level;
    if (ceiling > .005) {
        // The light fittings lie in the plane of the slab. A shallow
        // sight line has a longer filter footprint along its depth.
        float x = uv.x + side.x * depth;
        float footprint = px / max(.186, side.y);
        float bar = foldedJoint(x - level, 2.91, office ? .84 : .169, px) *
                    foldedJoint(depth - .91, 1.61, office ? .093 : .176, footprint);
        overhead += bar * (office ? 2.79 : 1.67);
        overhead *= 1. - .29 * foldedJoint(depth, .611, .019, footprint);
    }
    float light = mix(wall, overhead, ceiling);
    float floorDepth = (h + sill) / max(.058, -side.y);
    float floorMask = smoothstep(.0, .17, -side.y) * (1. - smoothstep(span - .39, span, floorDepth));
    light = mix(light, .092 + .121 * suite, floorMask);
    if (office && fine > .001) {
        vec2 near = vec2(uv.x, h) + side * (1.04 + level * .92);
        float pitch = 1.61 + .31 * level;
        float desk = floor(near.x / pitch);
        float key = hash12(vec2(desk, level));
        near.x -= pitch * (desk + .5);
        float pxDesk = blur * 1.13;
        float monitor = box(near - vec2(.43 * (key - .5), .721 + .114 * key),
                            vec2(.344, .198), vec2(pxDesk));
        float stand = box(near - vec2(.43 * (key - .5), .42), vec2(.043, .171), vec2(pxDesk));
        float table = band(near.y - .34, .058, pxDesk);
        float legs = band(abs(near.x) - .633, .053, pxDesk) * band(near.y + .111, .454, pxDesk);
        float chair = box(near - vec2(.396 * (key - .5), .163), vec2(.293, .327), vec2(pxDesk));
        float solid = max(max(monitor, stand), max(max(table, legs), chair));
        float roomDivider = foldedJoint(uv.x + side.x * 2.15, 6.1, .129, px);
        light *= 1. - .923 * fine * max(solid * step(.164, key), roomDivider);
    }
    light = mix(light, .191 + .279 * suite, clamp(fabric, 0., 1.));
    return mix(1., light, detail);
}

// A room shares curtains or blinds across several neighbouring panes.
// The cloth is behind the facade, so its apparent position changes when
// the camera goes past the window. All detail is in metres or bay units.
void windowDetail(vec2 q, vec2 aa, vec2 cell, vec2 unit, vec2 opening, vec3 ray, float px, float dist,
                  float show, float lit, bool elevated, inout vec3 wall, inout float pane, inout vec3 inside,
                  inout float tint, inout float reflectance, inout vec3 coating, inout float transmission) {
    uint code = style.z >> 8u, seed = style.y;
    if (show <= .005) return;
    uint city = districtOf(code);
    bool curtain = (style.x & 0x04000000u) != 0u;
    if (!curtain && px > 1.7) return;
    bool home = (style.x & 0x01000000u) != 0u;
    bool first = cell.y < 1.;
    uint model = curtainType(city, seed);
    float edge = float(style.z >> 20u) * .125;
    float facing = floor(dot(normal.xz, vec2(17., 53.)));
    float room = hash12(cell + vec2(facing, floor(edge)) + float(seed & 511u));
    float suiteSize = curtain ? 2. + float((seed >> 14u) & 3u) : 2.;
    float suite = hash12(vec2(floor(cell.x / suiteSize), cell.y) + float(seed & 1023u) + facing);
    float level = hash12(vec2(cell.y, float(seed & 255u)));
    float detail = 1. - smoothstep(.32, 1.7, px);
    float near = 1. - smoothstep(.12, .58, px);
    float random = mix(suite, room, curtain ? .37 : .74);
    if (curtain && !elevated) {
        if (model == bronze) {
            coating = mix(vec3(.047, .038, .033), vec3(.117, .089, .068), suite);
            reflectance = .191 + .11 * level;
        } else if (model == unitized) {
            coating = mix(vec3(.033, .062, .083), vec3(.077, .127, .138), suite);
            reflectance = .391 + .149 * level;
        } else {
            coating *= .78 + .46 * level;
            reflectance = .29 + .117 * level;
        }
    }
    if (px > 1.7) return;
    vec2 pos = q * unit;
    float view = max(.22, abs(dot(ray, normal)));
    vec2 side = vec2(dot(ray, vec3(-normal.z, 0., normal.x)), ray.y) / view;
    vec2 inward = pos + side * (curtain ? .28 : .346);
    vec2 size = opening * unit;
    float blur = .012 + .61 * px;
    if (first && !home) {
        displayBay(pos, size, side, city, seed, suite, room, px, curtain, wall, pane, inside);
        // Unfitted frontage, or a distant continuation of a shop row.
        // Adjacent bays share a single room and its vanishing point.
        if (pane > .04 && px < .151 && dist < 121. && mappedRooms()) {
            vec2 extent = vec2(unit.x * suiteSize, .963 * unit.y);
            vec2 local = vec2((mod(cell.x, suiteSize) + .5) * unit.x, unit.y * .54) + pos;
            int slot = curtain ? 12 + int(3.99 * suite) : int(15.99 * suite);
            vec3 roomImage = roomBox(local, extent, side, 3.1 + 1.31 * suite, slot, px, suite);
            float weight = (1. - smoothstep(.046, .151, px)) * (1. - smoothstep(76., 121., dist));
            if (!curtain && suite < .18)
                weight *= 1. - smoothstep(1.73, 2.65, uv.y);
            inside = mix(inside, roomImage * 2.42, .91 * weight);
            float illumination = dot(roomImage, vec3(.27, .67, .06));
            transmission = mix(transmission, clamp(.108 + illumination * 7.8, .128, 1.67), weight);
        }
        return;
    }
    if (pane > .005) {
        // The top of a lowered blind is fixed to the lintel. Individual
        // flats have curtains drawn back by different amounts.
        bool office = curtain || (elevated ? !home : uv.z > 42.) || (city == japanCity && !home);
        float drop = office ? smoothstep(.5, .97, random) : smoothstep(.69, .96, random);
        float shade = size.y * (1. - 1.86 * drop);
        float cover = smoothstep(shade - blur, shade + blur, inward.y);
        cover *= smoothstep(.07, .31, drop);
        float span = size.x * (.34 + .84 * random);
        float drapes = smoothstep(span - blur, span + blur, abs(inward.x));
        if (office || room > .77) drapes = 0.;
        float slat = foldedJoint(inward.y, .047, .011, px);
        float folds = .82 + .18 * cos(inward.x * 39. + random * 4.3) * (1. - smoothstep(.023,.161,px));
        float fabric = max(cover * (1. - .53 * slat), drapes * folds);
        if ((frame.sun.y < .085 || (elevated && office)) && px < .74)
            transmission = roomTransmission(pos, size, side, unit.y * .54 - size.y,
                                            px, office, level, suite, fabric);
        vec3 linen = mix(vec3(.287, .278, .262), vec3(.622, .553, .447), suite);
        if (office) linen = mix(vec3(.135, .141, .153), vec3(.246, .234, .214), suite);
        float direct = max(0., dot(frame.sun.xyz, normal)) * lit;
        if (elevated && office) linen *= curtain ? 1.37 : 2.22;
        inside += linen * (fabric * detail * (.78 + .39 * direct));
        float limit = elevated ? 185. : 82.;
        float blurLimit = elevated ? .172 : .108;
        if (dist < limit && px < blurLimit && fabric < .972 && mappedRooms()) {
            float weight = (1. - smoothstep(.031, blurLimit, px)) *
                           (1. - smoothstep(elevated ? 92. : 43., limit, dist)) * (1. - fabric);
            vec2 extent = vec2(suiteSize * unit.x, unit.y);
            vec2 local = vec2((mod(cell.x, suiteSize) + .5) * unit.x, .54 * unit.y) + pos;
            vec3 image = upperRoom(local, extent, side, px, suite, level, office);
            coating *= 1. - (office ? .159 : .38) * weight;
            inside += image * weight * (.946 + 1.31 * level) * (office ? .74 : 1.);
            float illumination = dot(image, vec3(.27, .67, .06));
            float radiance = clamp(.131 + illumination * 7.9, .141, 1.73);
            transmission = mix(transmission, transmission * radiance, weight);
        }
        tint *= 1. - .21 * fabric * detail;
        if (curtain && near > .01) {
            // Looking up through glass reveals the underside of the
            // next slab, with recessed lights and suspended ceiling grid.
            float depth = (size.y - pos.y) / max(.057, side.y);
            float ceiling = smoothstep(.019, .17, ray.y) * (1. - smoothstep(3.8, 5.7, depth));
            float x = uv.x + depth * side.x;
            float tile = max(foldedJoint(x, 1.22, .024, px), foldedJoint(depth, .613, .021, px));
            float lamp = foldedJoint(x - .61, 2.44, .32, px) * foldedJoint(depth - .347, 1.84, .141, px);
            float lampLevel = .19 + .44 * step(.53, level);
            vec3 grid = vec3(.181, .183, .176) * (1. - .56 * tile) + vec3(.98, .939, .846) * lamp * lampLevel;
            inside += grid * (near * ceiling * (1. - fabric));
            float slab = band(q.y + opening.y - .057, .052, aa.y);
            inside += vec3(.116, .12, .121) * slab * near;
        }
    }
    if (elevated) return;
    float mask = 0.;
    vec3 trim = vec3(.055, .058, .057);
    if (curtain) {
        // Horizontal pressure plates on expressed systems. Near structural
        // steel carries real vertical fins on the street-facing facades.
        float plate = band(q.y + opening.y - .008, .012, aa.y);
        float post = band(q.x - .434, .016, aa.x);
        if (model == framed || model == bronze)
            mask = max(plate, post);
        if (model == fins)
            mask = max(plate, .94 * band(q.x, .014, aa.x));
        trim = model == framed ? vec3(.182,.197,.201) : vec3(.043, .047, .05);
    } else if (!first) {
        bool wide = opening.x > .39;
        // A broad punched opening is often a pair of sashes sharing a
        // sill, with a masonry or metal jamb between the lights.
        if (wide && (city == italyCity || city == yorkCity || city == bayCity)) {
            float jamb = band(q.x, city == italyCity ? .072 : .041, aa.x);
            mask = max(jamb, .88 * band(abs(q.x) - .255, .012, aa.x));
            trim = mix(wall, vec3(.093, .087, .078), .52);
        }
        if (city == yorkCity && finishOf(code) == brickWall && (seed & 512u) != 0u) {
            mask = max(mask, max(band(q.y + .101, .012, aa.y), band(abs(q.x) - .174, .011, aa.x)));
            trim = vec3(.049, .051, .048);
        }
        if (city == italyCity && seed % 4u != 0u && room > .76) {
            float part = room > .947 ? opening.x * 1.06 : .099 + .145 * suite;
            float gate = band(abs(q.x) - opening.x + .5 * part, .5 * part, aa.x);
            mask = max(mask, gate);
            trim = shutterColour(seed) * (.97 - .47 * foldedJoint(uv.y, .073, .018, px));
        }
        if (city == japanCity && uv.z < 48. && (home || (seed & 2u) != 0u)) {
            float rail = band(q.y + .071, .017, aa.y);
            float panel = band(q.y + .235, .136, aa.y);
            float post = band(q.x - .33, .016, aa.x);
            float cue = smoothstep(82., 159., dist);
            mask = max(rail, max(.76 * panel, post * panel)) * cue;
            trim = mix(vec3(.104, .118, .127), vec3(.281, .293, .286), suite) * (1. - .57 * rail);
        }
        if (city == parisCity || city == alpineCity) {
            float fade = smoothstep(59., 139., dist);
            float rail = band(q.y + .058, .018, aa.y);
            float post = foldedJoint(uv.x, .172, .024, px);
            float panel = band(q.y + .184, .111, aa.y);
            float guard = city == alpineCity ? max(rail, panel * (.68 + .32 * post)) : max(rail, panel * post);
            mask = max(mask, fade * guard);
            trim = city == alpineCity ? vec3(.113, .069, .038) : vec3(.034, .037, .035);
        }
    }
    if (home && (city == britishCity || city == northAmericaCity) && opening.x < .214) {
        // Meeting rail, sashes and optional glazing bars. Keep the
        // thinner muntins subordinate to the milled timber surrounds.
        float rail = band(q.y-.006,.011,aa.y);
        float glazing = band(abs(q.x)-opening.x/3.,.0035,aa.x);
        float crossbar = band(abs(q.y)-.14,.0035,aa.y);
        float joinery = max(glazing,crossbar) * (1.-smoothstep(.012,.055,px));
        bool divided = (seed&3u)==1u || (city==britishCity && (seed&1u)!=0u);
        mask = max(rail,divided ? joinery : 0.);
        trim = mix(vec3(.423,.374,.32),vec3(.683,.628,.531),suite);
    }
    if (home && city == japanCity) {
        float jamb = band(q.x,.012,aa.x);
        float rail = band(q.y+.114,.014,aa.y);
        mask = max(mask,max(jamb,.8*rail));
        trim = mix(vec3(.056,.053,.051),vec3(.179,.189,.183),level);
    }
    float aperture = box(q, opening, aa);
    mask *= detail * aperture;
    wall = mix(wall, trim, mask);
    pane *= 1. - mask;
    // Projecting AC sleeves on a minority of older walk-ups. Window
    // units rest on the sash, with horizontal fins and a control strip.
    if (!curtain && city == yorkCity && finishOf(code) == brickWall && !first && room > .893 &&
        edge - unit.x * (cell.x + .5) > .59) {
        vec2 p = pos + vec2(.13, size.y - .039);
        float unitBody = box(p, vec2(.343, .196), vec2(blur)) * near;
        float vent = box(p + vec2(.054, .0), vec2(.233, .138), vec2(blur));
        float grille = .62 + .23 * foldedJoint(p.y, .047, .013, px);
        vec3 body = vec3(.392, .378, .338) * (1. - grille * vent);
        wall = mix(wall, body, unitBody);
        pane *= 1. - unitBody;
    }
}

// GGX distribution with separable Smith masking, expressed in the same
// irradiance/pi convention as the existing diffuse light.
float buildingSpecular(vec3 ray, vec3 n, vec3 sun, float rough, float f0) {
    float nl = max(dot(n, sun), 0.);
    float nv = clamp(-dot(n, ray), .015, 1.);
    if (nl <= .001) return 0.;
    vec3 delta = sun - ray;
    vec3 h = delta * inversesqrt(max(.0001, dot(delta, delta)));
    float nh = clamp(dot(n, h), 0., 1.);
    float vh = clamp(dot(sun, h), 0., 1.);
    float a2 = rough * rough * rough * rough;
    float t = 1. + nh * nh * (a2 - 1.);
    float d = a2 / (t * t);
    float gV = nv + sqrt(nv * nv * (1. - a2) + a2);
    float gL = nl + sqrt(nl * nl * (1. - a2) + a2);
    float fresnel = mix(f0, 1., pow(1. - vh, 5.));
    return min(3.7, fresnel * d * nl / (gV * gL));
}
#endif
