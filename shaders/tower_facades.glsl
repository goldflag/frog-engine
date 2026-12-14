#ifndef FROG_TOWER_FACADES
#define FROG_TOWER_FACADES

// The first five systems have projecting mullions in facade_details.cpp.
// The other systems retain opaque piers between punched openings.
const uint decoShaft = 5u, loftBlock = 6u, brickFlats = 7u, precast = 8u, gallerySlab = 9u;
uint towerType(uint city, uint age, uint seed, bool curtain, bool home) {
    if (curtain) return curtainType(city, seed);
    if (home) return brickFlats;
    if (city == yorkCity) {
        bool old = age == 2u || age == 3u;
        if (age == 3u && uv.z >= 60. && (uv.z > 126. || (seed & 16u) == 0u)) return decoShaft;
        if (old || (age <= 1u && uv.z < 68.)) return loftBlock;
        if (age == 4u && uv.z < 82. && (seed & 8u) != 0u) return brickFlats;
    }
    if ((city == japanCity || city == eastAsiaCity) && uv.z < 87. && (seed & 4u) != 0u)
        return gallerySlab;
    return precast;
}

// Work in metres. Integrate narrow frame members over a pixel rather than
// thickening the members as the camera leaves the street.
float stripMask(float p, float radius, float blur) {
    return clamp((radius + blur - abs(p)) / (2. * blur), 0., min(1., radius / blur));
}
vec2 panelMask(vec2 p, vec2 extent, vec2 blur) {
    return clamp((extent + blur - abs(p)) / (2. * blur), vec2(0.), min(vec2(1.), extent / blur));
}

struct Elevation {
    vec3 wall, coating;
    vec2 ripple;
    float pane, tint, reflectance, window;
};

Elevation towerElevation(uint model, uint age, float span, vec3 pigment, vec3 ray, vec3 n, vec3 sun,
                         float scale, float facing, float skyView, inout vec2 unit, inout vec2 cell,
                         inout vec2 q, out vec2 opening, inout float rough, inout float direct) {
    uint code = style.z >> 8u, seed = style.y, city = districtOf(code);
    bool curtain = model <= framed, deco = model == decoShaft, loft = model == loftBlock;
    bool apartment = model == brickFlats, gallery = model == gallerySlab;
    bool japan = city == japanCity, london = city == britishCity;
    bool postwar = model == bronze && age == 4u;
    float variety = float((seed >> 12) & 255u) / 255.;
    float character = float(seed & 255u) / 255.;
    float top = uv.z - uv.y;
    float level = max(1., round(uv.z / unit.y));
    bool podium = cell.y <= min(3., floor(.115 * level));
    bool tallBrick = deco && finishOf(code) == brickWall && uv.z >= 154.;
    bool fluted = tallBrick || (deco && (seed & 0x380u) == 0u);
    float axis = uv.x - .5 * span;
    float column = cell.x;
    if ((style.x & 0x02000000u) != 0u) {
        // Surveyed stair and plant enclosures have the parent's masonry
        // or a screened metal casing, even on the smallest terrace.
        opening = vec2(.2);
        float bay = (fract(axis / 2.19 + .5) - .5) * 2.19;
        float rib = stripMask(bay, .131, max(.009, scale * .61 / facing));
        float cap = stripMask(top - .27, .155, max(.01, scale * .55));
        float louver = foldedJoint(uv.y, .145, .054, scale);
        bool stone = age == 3u && uv.z > 69.;
        vec3 wall = stone ? vec3(.372, .342, .308) : pigment;
        float shade = max(.012, scale * .55);
        float recess = stripMask(abs(bay) - .24, .092, shade);
        float low = stripMask(top - 4.081, .087, shade);
        wall *= 1. + .22 * cap + .43 * rib - .42 * recess - .239 * low - (stone ? .073 : .41) * louver;
        if (stone) {
            float slit = stripMask(abs(bay) - .708, .19, shade) * stripMask(top - 2.94, .726, shade);
            float hood = stripMask(top - 2.11, .095, shade);
            wall = mix(wall, vec3(.097, .092, .081) * (1. - .46 * louver), slit);
            wall *= 1. + .23 * hood;
        }
        return Elevation(wall, vec3(0.), vec2(0.), 0., 0., 0., 0.);
    }
    if (fluted) {
        // A central triplet, then pairs divided by wider projecting piers.
        // The size of a light remains human-scaled across the setbacks.
        unit.x = shaftPitch(seed);
        axis += shaftShift(((style.x >> 28u) << 2u) | sectionOf(code), span, unit.x);
        float a = abs(axis) / unit.x;
        float group = max(0., floor((a - 1.83) / 2.66) + 1.);
        float light = group == 0. ? min(round(a), 1.) : step(2.66 * group + .5, a);
        column = sign(axis) * (group * 2. + light);
        cell.x = 64. + column;
        q.x = axis / unit.x - sign(axis) * (group * 2.66 + light);
    }
    if (deco && !fluted) {
        // Light stock brick and limestone offices typically keep their
        // lintels and repeat a wider pier every two or three windows.
        float bays = max(1., round(span / (1.751 + .496 * character)));
        unit.x = max(1.5, span / bays);
        cell.x = floor(uv.x / unit.x);
        q.x = fract(uv.x / unit.x) - .5;
    }
    bool dark = fluted && span >= 10. && abs(column) <= (tallBrick && span > 18. ? 3. : 1.);
    float key = float(seed & 1023u);
    float window = hash12(cell + vec2(key, float((seed >> 10) & 1023u)));
    float floorBand = hash12(vec2(cell.y, key));
    float group = hash12(vec2(floor(cell.x / 3.), cell.y) + key);
    // A shaft has a deeper return at the plaster or stone pier than at
    // the lintel. Unitized glass has only the projecting pressure plate.
    opening = curtain ? curtainOpening(city, seed) :
              deco ? vec2(.303, .284) : loft ? vec2(.394, .338) : apartment ? vec2(.302, .279) :
              gallery ? vec2(.467, .418) : vec2(.356, .342);
    if (podium && !apartment && !gallery) opening = max(opening, vec2(.389, .39));
    if (model == precast && japan) opening = vec2(.429, .298);
    if (model == bronze && japan) opening = vec2(.377, .305);
    if (postwar) opening = vec2(.43, .362);
    if (apartment && mod(cell.x + 1., 5.) == 0.) opening.x = .19;
    if (deco && !fluted) opening = vec2(.273 + .062 * variety, .318);
    float depth = curtain ? (model == fins ? .242 : .076) :
                  deco ? (dark ? .305 : .186) : gallery ? .745 : .203;
    vec3 tangent = vec3(-n.z, 0., n.x);
    vec2 slope = vec2(dot(ray, tangent), ray.y) / max(.15, facing);
    vec2 blur = max(vec2(.008), .58 * scale * sqrt(1. + slope * slope));
    vec2 px = blur * 1.72;
    vec2 far = smoothstep(vec2(.34), vec2(1.06), px / unit);
    float near = 1. - max(far.x, far.y);
    vec2 pos = q * unit;
    vec2 extent = opening * unit;
    vec2 offset = clamp(slope * depth, -.73 * unit, .73 * unit);
    vec2 throat = max(vec2(0.), extent - abs(offset) * .5);
    vec2 aperture = panelMask(pos, extent, blur);
    vec2 clip = panelMask(pos + offset * .5, throat, blur);
    float centre = uv.x - pos.x;
    float fit = smoothstep(-.04, .207, min(centre, span - centre) - extent.x);
    // Narrow service enclosures and blank returns carry the same stone.
    float view = fit * smoothstep(.175, .58, top);
    vec2 visible = mix(clip, throat * 2. / unit, far);
    float glass = visible.x * visible.y * view;
    float reveal = max(0., aperture.x * aperture.y - clip.x * clip.y) * view * near;
    vec2 inner = pos + offset;
    float frameWidth = curtain ? .039 : .072;
    vec2 edged = panelMask(pos, extent + frameWidth, blur);
    float trim = clamp(edged.x * edged.y - aperture.x * aperture.y, 0., 1.) * view * near;
    float head = stripMask(pos.y - extent.y - .077, .057, blur.y);
    float lower = stripMask(pos.y + extent.y + .084, .069, blur.y);
    float jamb = stripMask(abs(pos.x) - extent.x - .072, .051, blur.x);
    float edge = unit.x * .5 - abs(pos.x);
    float rail = unit.y * .5 - abs(pos.y + .04 * unit.y);
    float cap = stripMask(top - .195, .162, blur.y);
    vec3 wall = pigment;
    vec3 framePaint = vec3(.054, .057, .055);
    vec3 coating = vec3(.017, .026, .033);
    float reflectance = .108 + .068 * character;
    float mullion = 0.;
    float opaque = 0.;
    if (!curtain) {
        uint finish = finishOf(code);
        vec3 masonry = wallScan(wall, finish, uv.xy, vec2(character, variety), max(px.x, px.y), n, sun,
                                 glass, rough, direct);
        wall = mix(masonry, pigment, deco ? .39 : .06);
        // Water marks below the projecting sills and the parapet share
        // their origin with the architectural features above them.
        if (near > .05) {
            float stain = lattice(uv.xy * vec2(1.83, .191) + vec2(key, variety)).x;
            float drip = smoothstep(.28, .83, .5 - q.y) *
                         (1. - smoothstep(.055, .34, abs(abs(pos.x) - extent.x)));
            float wash = 1. - smoothstep(.52, 3.41, top);
            wall *= 1. + near * (.21 * stain - .17 * drip - .24 * wash);
        }
        if (deco) {
            // Buff brick shoulders, dark terra-cotta spandrels and fluted
            // lighter stone. The cap relief terminates under the parapet.
            vec3 stone = mix(wall, vec3(.454, .431, .391), tallBrick ? .51 : .19);
            float groupSize = 2. + float((seed >> 17u) & 1u);
            bool strong = !fluted && mod(cell.x, groupSize) == 0.;
            float pierGap = stripMask(pos.x + .5 * unit.x, .157, blur.x);
            float streak = hash12(vec2(cell.x, key + 9.));
            wall = stone * (.93 + .11 * streak + near * (strong ? .21 : -.141) * pierGap);
            if (!fluted) {
                float spandrel = stripMask(pos.x, extent.x + .068, blur.x);
                float patina = variety < .33 ? .54 : .164;
                wall *= 1. - patina * spandrel * near;
                wall *= 1. - .24 * stripMask(rail, .058, blur.y) * near;
            }
            float radius = extent.x + .051;
            float shaft = mix(stripMask(pos.x, radius, blur.x), 2. * radius / unit.x, far.x);
            float capital = 1. - smoothstep(1.6, 3.53, top / unit.y);
            float chevron = stripMask(top - 6.4 - .61 * abs(pos.x), .148, blur.y);
            float relief = max(chevron, jamb) * capital;
            float pier = stripMask(abs(pos.x) - radius - .134, .107, blur.x);
            wall *= 1. + near * (.21 * pier - .31 * jamb - .24 * lower * aperture.x + .4 * relief);
            if (dark && !podium) {
                coating = vec3(.03, .052, .061);
                reflectance = .185;
                vec3 tile = mix(vec3(.044, .038, .037), vec3(.025, .031, .038), character);
                float chevron = stripMask(rail - .52 * abs(pos.x), .021, blur.y);
                tile *= 1. + .27 * floorBand + near * (.82 * lower + .44 * head - .43 * jamb + .21 * chevron);
                wall = mix(wall, tile, shaft * fit * smoothstep(2.54, 3.35, top / unit.y));
            }
            if (fluted && top < 4.75 * unit.y) {
                // Pale ornament steps up at the ends of the darker strips.
                float cusp = top - (abs(column) <= 1. ? 10.1 : 13.1) - 1.08 * abs(pos.x);
                float panel = stripMask(pos.x, .732, blur.x);
                float finial = panel * (1. - smoothstep(-blur.y, blur.y, cusp));
                float fold = stripMask(cusp + .451, .116, blur.y);
                float carving = foldedJoint(pos.x, .138, .043, px.x);
                vec3 fluting = vec3(.643, .61, .563) * (.972 + .27 * fold + .118 * chevron - .19 * carving);
                wall = mix(wall, fluting, finial * near);
                trim *= 1. - finial;
                reveal *= 1. - finial;
                glass *= 1. - finial;
            }
            mullion = stripMask(inner.y - .024, .042, blur.y);
        } else {
            bool ribbed = model == precast && !japan;
            float joint = stripMask(edge, .113, blur.x);
            float banding = stripMask(rail, .138, blur.y);
            float bay = stripMask(abs(pos.x) - extent.x - .172, .075, blur.x);
            wall *= 1. + near * ((ribbed ? .22 : .091) * joint - .31 * jamb - .29 * head +
                                .14 * bay + .22 * lower - (loft ? .269 : .122) * banding);
            if (loft) {
                float stone = stripMask(top - .438, .246, blur.y);
                wall = mix(wall, vec3(.108, .112, .102), near * stone);
                wall *= 1. - .36 * stripMask(top - .764, .069, blur.y) * near;
                framePaint = mix(vec3(.042), vec3(.147, .14, .12), character);
            }
            if (ribbed) {
                float strip = mix(aperture.x, 2. * opening.x, far.x);
                wall = mix(wall, wall * .35 + vec3(.022, .027, .031), strip * .87);
            }
            if (gallery || (japan && !apartment)) {
                wall *= 1. - .56 * near * stripMask(pos.y - extent.y - .051, .124, blur.y);
                wall = mix(wall, vec3(.42, .41, .391), .68 * near * banding);
            }
            mullion = max(stripMask(inner.x, loft ? .055 : .029, blur.x),
                          stripMask(inner.y - (apartment ? .07 : .37), .029, blur.y));
            if (loft && (seed & 4u) != 0u)
                mullion = max(mullion, stripMask(abs(inner.x) - .54 * extent.x, .023, blur.x));
        }
    } else {
        // The opaque insulated panel behind the floor edge is optically
        // distinct from the vision glass even on a flush unitized system.
        bool bronzeGlass = (model == bronze && !london) || (age == 4u && model == framed);
        bool silver = london || japan || (seed & 1024u) != 0u;
        vec3 metal = silver ? vec3(.368, .381, .379) : vec3(.148, .15, .145);
        vec3 film = mix(vec3(.018, .046, .061), vec3(.064, .094, .106), variety);
        if (age == 4u) film *= vec3(.86, 1.19, 1.07);
        coating = bronzeGlass ? vec3(.055, .041, .033) : film;
        reflectance = bronzeGlass ? .193 : model == unitized ? .423 : .31;
        reflectance += .093 * (floorBand - .5);
        vec3 enamel = bronzeGlass ? vec3(.041, .032, .027) : film * (.73 + .76 * character);
        framePaint = bronzeGlass ? vec3(.084, .062, .048) : metal * .41;
        float rib = stripMask(edge, model == fins ? .152 : .056, blur.x);
        float slab = stripMask(rail, model == ribbon ? .224 : .063, blur.y);
        float anchor = stripMask(rail - .109, .042, blur.y);
        float side = mix(aperture.x, 2. * opening.x, far.x);
        wall = enamel;
        if (model == ribbon) wall = mix(metal, pigment, .31);
        if (postwar) {
            framePaint = vec3(.041, .038, .035);
            wall = vec3(.056, .053, .052);
            coating = vec3(.066, .056, .044);
        }
        if (model == fins) wall = mix(mix(pigment, vec3(.432, .42, .39), .46), enamel, side);
        if (model == framed) {
            float spine = mod(cell.x, 3.) == 0. ? 1. : 0.;
            rib = max(rib, spine * stripMask(pos.x + unit.x * .5 - .088, .078, blur.x));
        }
        float pressure = max(rib, slab);
        if (model == unitized) pressure *= .37;
        if (japan) {
            // Marunouchi offices use shallow continuous sunshades
            // over dark ribbons, or tall paired light stone fins.
            vec3 precastPanel = mix(vec3(.448, .44, .406), vec3(.629, .611, .554), variety);
            if (model == fins) {
                wall = mix(precastPanel, enamel, side);
                pressure = max(pressure, .68 * stripMask(edge - .183, .066, blur.x));
            }
            if (model == ribbon) wall = mix(metal, precastPanel, .72);
            if (model == bronze) {
                // Russet tiled spandrels and a bronze glazing bar.
                wall = mix(vec3(.142, .076, .051), vec3(.311, .157, .106), variety);
                float joint = foldedJoint(uv.y, .131, .011, scale);
                wall *= 1. - near * (.19 * joint + .42 * jamb + .19 * head);
                framePaint = wall * .67;
                coating = vec3(.038, .044, .047);
            }
            pressure = max(pressure, stripMask(rail, .128, blur.y));
        }
        if (london && model == framed) metal = mix(metal, vec3(.388, .414, .418), .48);
        wall = mix(wall, bronzeGlass ? framePaint : metal, pressure * near);
        wall *= 1. + near * (.19 * rib + .33 * anchor - .49 * jamb - .42 * head - .18 * lower);
        wall *= .931 + .122 * group;
        if (model == framed || model == bronze)
            mullion = stripMask(inner.y + extent.y - .278, .023, blur.y);
        if (japan) {
            float eave = stripMask(pos.y - extent.y + .103, .082, blur.y);
            coating *= 1. - .41 * eave * near;
            reflectance *= .81;
        }
        // A louvred service level interrupts selected floor groups. Keep
        // short buildings clear and align the plant screen to the slab.
        float interval = 13. + float((seed >> 15u) & 7u);
        bool service = level > 24. && ((!postwar && cell.y < level - 3. && mod(cell.y + 2., interval) == 0.) ||
                       (cell.y == level - 1. && (seed & 4u) != 0u));
        if (service) {
            float slat = foldedJoint(uv.y, .139, .063, scale);
            wall = mix(enamel * .69, metal * .64, (.28 + .37 * slat + .33 * rib) * near);
            opaque = 1.;
        }
    }
    // Shadow the inset from the sun and light the visible side returns.
    vec2 light = vec2(dot(tangent, sun), sun.y) / max(.19, direct);
    vec2 sunMask = panelMask(inner + light * depth, extent, blur);
    float shade = mix(.76, sunMask.x * sunMask.y, near);
    float lined = clamp(near * mullion, 0., 1.);
    if (deco && !dark) wall *= vec3(.922, .949, 1.013);
    wall = mix(wall, framePaint, trim);
    wall *= 1. - reveal * (.43 + .28 * max(0., sign(slope.x) * dot(tangent, sun)));
    wall = mix(wall, framePaint, lined * glass);
    // Follow the ray to the front edge of a projecting mullion. At
    // grazing angles the near return eclipses the next pane. The same
    // projection toward the sun shades the panel behind the section.
    if ((curtain || deco || model == precast) && near > .01 && px.x < .95) {
        float pitch = unit.x * .5;
        float reach = deco ? .135 : model == fins ? .241 : model == unitized ? .032 : postwar ? .176 : .104;
        float halfPost = deco ? .092 : model == fins ? .112 : postwar ? .054 : .036;
        float dx = clamp(reach * slope.x, -pitch, pitch);
        float sx = clamp(reach * light.x, -pitch, pitch);
        float post = pos.x - (pos.x < 0. ? -1. : 1.) * (deco ? extent.x + .176 : pitch);
        float capMask = stripMask(post - dx, halfPost, blur.x);
        float section = stripMask(post - .5 * dx, halfPost + .5 * abs(dx), blur.x);
        float shadow = stripMask(post + .5 * sx, halfPost + .5 * abs(sx), blur.x);
        float face = near * section;
        float side = max(0., section - capMask) * near;
        float lightSide = max(0., -sign(dx) * dot(tangent, sun));
        direct = mix(direct * (1. - .84 * shadow * (1. - face) * near), lightSide, side);
        vec3 nose = curtain ? framePaint : pigment;
        if (model == fins || (london && model == framed))
            nose = mix(pigment, vec3(.43, .44, .438), .68);
        wall = mix(wall, nose * (1. + .21 * capMask - .14 * side), face);
        glass *= 1. - face;
    }
    wall = mix(wall, pigment * 1.08, cap * near);
    glass *= (1. - .947 * lined) * (1. - opaque);
    if (gallery) {
        // The rail sits in front of the recessed glass, with a narrow
        // bright cap and a translucent windbreak on the deeper decks.
        vec2 railPos = pos + slope * .098;
        float railMask = stripMask(railPos.y + .91, .406, blur.y);
        float post = stripMask(railPos.x, .027, blur.x);
        float bar = stripMask(railPos.y + .461, .044, blur.y);
        float balcony = max(railMask * (.76 + .24 * post), bar) * near;
        wall = mix(wall, mix(vec3(.091, .117, .122), pigment, .91 * bar), balcony);
        glass *= 1. - balcony;
    }
    if (apartment && near > .01 && window > .746 && view > .5) {
        // Window-mounted condensers with an offset cabinet and vent.
        vec2 duct = pos - vec2(min(.316, extent.x - .387), .167 - extent.y) - .218 * slope;
        vec2 casing = panelMask(duct, vec2(.336, .209), blur);
        vec2 grille = panelMask(duct + vec2(.058, 0.), vec2(.231, .145), blur);
        float slots = foldedJoint(duct.y, .037, .019, px.y);
        float cover = casing.x * casing.y * near;
        vec3 enamel = vec3(.469, .461, .438) * (1. - grille.x * grille.y * (.61 + .32 * slots));
        wall = mix(wall, enamel, cover);
        glass *= 1. - cover;
    }
    float exposure = (.86 + .14 * skyView) * mix(.76, 1.05, smoothstep(.13, .83, uv.y / uv.z));
    float tint = exposure * mix(.973, (.868 + .286 * window) * (.74 + .41 * group), near);
    coating *= (.67 + .34 * shade) * mix(1., .68 + .61 * floorBand, near);
    vec2 ripple = (q * q * q * .059 + vec2(window - .5, floorBand - .5) * .006) * near;
    float rain = weatherRain();
    if (rain > .01) {
        // wind.xy and the façade normal are in the chart's east/south
        // basis. The lee wall stays relatively dry under the eaves.
        float wet = rain * (.14 + .86 * smoothstep(-.91, 5.1, -dot(n.xz, frame.wind.xy)));
        float wash = .5;
        if (px.x < .27) {
            vec3 rivulet = lattice(uv.xy * vec2(7.2, .57) + vec2(key, frame.wind.w * .113));
            wash += rivulet.x * (1. - smoothstep(.041, .27, px.x));
            ripple += rivulet.yz * (.014 * wet * (1. - smoothstep(.042, .27, px.x)));
        }
        wall *= 1. - wet * (.117 + .23 * wash);
        rough = mix(rough, .296, .64 * wet);
        reflectance += .049 * wet;
    }
    float frost = snowfall();
    if (frost > .01)
        wall = mix(wall, vec3(.69, .731, .763), frost * near * max(.81 * cap, .419 * lower * aperture.x));
    return Elevation(wall, coating, ripple, glass, tint, reflectance, window);
}

// Electric light in occupied suites. Groups of lamps share a tenant colour
// and the space between luminaires still resolves a dimmer back wall.
vec3 officeGlow(vec2 cell, uint seed, float pane, float transmission, float px, float night) {
    float key = float(seed & 1023u);
    float level = hash12(vec2(cell.y, key + 11.));
    uint code = style.z >> 8u;
    bool modern = (style.x & 0x04000000u) != 0u;
    bool period = coverOf(code) == 3u && finishOf(code) == brickWall;
    bool bronzeOffice = modern && coverOf(code) == 4u && curtainType(yorkCity, seed) == bronze;
    float group = modern ? 2. + float((seed >> 16u) & 3u) : 1.34 + .96 * level;
    float suite = floor((cell.x + 2. * level) / group);
    float tenant = hash12(vec2(suite, cell.y) + key);
    float building = hash12(vec2(key, float((seed >> 10u) & 1023u)));
    float shift = hash12(vec2(floor(cell.y / 3.), key));
    float activity = mix(.41 + .42 * building, .052 + .33 * building, night);
    float bank = smoothstep(.09, .61, level);
    float share = activity * (.29 + .97 * bank) * (.47 + .73 * shift);
    float blind = hash12(cell + vec2(key, 537.));
    float room = mix(tenant, blind, modern ? .138 : .37);
    float on = smoothstep(.927, 1.07, room + share);
    if (modern) on = max(on, smoothstep(.946, .999, level));
    float desk = hash12(vec2(suite, key) + floor(cell.y * .5));
    float warm = clamp(.83 * desk + .18 * shift - .047 + (bronzeOffice ? .24 : 0.), 0., 1.);
    vec3 tungsten = modern ? vec3(.648, .427, .244) : vec3(.824, .359, .071);
    vec3 lamp = mix(vec3(.436, .481, .524), tungsten, smoothstep(.29, .87, warm));
    float power = (.336 + .77 * blind) * (.71 + .71 * level) * transmission;
    float dusk = 1. - smoothstep(.02, .213, frame.sun.y);
    float oldOffice = mix(.062, .933, smoothstep(.63, .91, blind));
    float day = bronzeOffice ? .137 : modern ? .016 : period ? oldOffice : .059;
    float intensity = mix(mix(day, .186, dusk), .619, night);
    float blur = smoothstep(.98, 3.96, px);
    float value = mix(on * power, .47 * share * (.78 + .41 * desk), blur);
    return lamp * (pane * intensity * value);
}
#endif
