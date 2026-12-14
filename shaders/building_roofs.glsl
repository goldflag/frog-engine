#ifndef FROG_BUILDING_ROOFS
#define FROG_BUILDING_ROOFS

// Analytic thickness in metres fades to the feature's mean well before
// a repeated feature can alias across an aerial view.
float foldedJoint(float x, float pitch, float radius, float px) {
    float d = (fract(x / pitch + .5) - .5) * pitch;
    float blur = max(.003, px * .53);
    float cover = band(d, max(radius, blur), min(radius, blur)) * min(1., radius / blur);
    return cover * (1. - smoothstep(.22, .87, px / pitch));
}
vec3 roofTint(uint cover, float v, inout float rough, inout float f0) {
    if (cover == zincRoof) {
        rough = .51 + .15 * v;
        f0 = .091;
        return mix(vec3(.132, .164, .187), vec3(.335, .366, .371), v);
    }
    if (cover == slateRoof)
        return mix(vec3(.077, .086, .103), vec3(.176, .185, .193), v);
    if (cover == clayRoof)
        return mix(vec3(.104, .042, .021), vec3(.247, .111, .051), v);
    if (cover == tileRoof) {
        rough = .47;
        return mix(vec3(.043, .053, .066), vec3(.147, .168, .181), v);
    }
    if (cover == panelRoof) {
        rough = .49;
        f0 = .085;
        return mix(vec3(.114, .144, .158), vec3(.345, .373, .377), v);
    }
    if (cover == paleRoof)
        return mix(vec3(.291, .276, .25), vec3(.474, .49, .491), v);
    if (cover == gravelRoof)
        return mix(vec3(.12, .109, .096), vec3(.27, .255, .229), v);
    return mix(vec3(.078, .077, .075), vec3(.181, .179, .169), v);
}

// An OSM outline often describes a whole block around a courtyard. Lay
// out several spans along its main axis, maintaining the surveyed envelope
// and the same ridge and valley locations at every screen resolution.
struct RoofBay {
    vec2 local;    // metres from the centre of this range
    vec2 halfSize;
    float end;     // distance to a true end wall of this range
    float key;
};
RoofBay roofBay(vec2 st, vec2 span, vec2 target, vec2 key) {
    float rows = max(1., floor(2. * span.y / target.y + .5));
    float depth = span.y / rows;
    float row = clamp(floor((st.y + span.y) / (2. * depth)), 0., rows - 1.);
    // Adjacent wings rarely share a line of party walls. Keep the eaves
    // locked, and slip the interior joints separately within each row.
    float slip = hash12(key + vec2(73., row)) - .5;
    float count = max(1., floor(2. * span.x / target.x + .51 + .86 * slip));
    float width = span.x / count;
    float i = clamp(floor((st.x + span.x) / (2. * width) - .53 * slip), 0., count - 1.);
    float left = i == 0. ? -span.x : (i + .53 * slip) * (2. * width) - span.x;
    float right = i + 1. == count ? span.x : (i + 1. + .53 * slip) * (2. * width) - span.x;
    vec2 local = vec2(st.x - (left + right) * .5, st.y + span.y - (2. * row + 1.) * depth);
    return RoofBay(local, vec2(.5 * (right - left), depth), span.x - abs(st.x), hash12(vec2(i,row) + key));
}

// Mineral colour and gloss are independent of the height of the light.
// The sampled normals are in a right-handed across / upslope frame. GLSL
// texture v increases down the source scan, so flip that coordinate.
vec3 roofCover(vec3 body, uint cover, vec2 st, vec2 key, vec2 across, float px, float strength,
               inout float rough, inout vec3 n) {
    if (px >= 1.45) return body;
    float fine = 1. - smoothstep(.27, 1.45, px);
    float grain = lattice(st * 1.63 + key).x;
    body *= 1. + fine * .21 * grain;
    bool pan = cover == clayRoof || cover == tileRoof;
    vec2 bump = vec2(0.);
    if (pan || cover == slateRoof) {
        // A repaired patch can span several rows of overlapping pans.
        // Its variation stays visible past the last resolved tile.
        float stain = lattice(st * vec2(.69, 1.41) + key).x;
        body *= 1. + fine * (pan ? .49 : .32) * stain;
        if (hasDetailScans() && cover != tileRoof) {
            if (px < .47) {
                float repeatM = pan ? 2.5 : 3.;
                SurfaceScan s = detailScan(pan ? clayScan : slateScan,
                                           vec2(st.x, -st.y) / repeatM + fract(key * .578),
                                           .86 * px / repeatM);
                float amount = (pan ? .94 : .76) * (1. - smoothstep(.081, .47, px));
                body *= mix(vec3(1.), s.color, amount);
                bump = s.slope * amount * (pan ? 1.22 : 1.);
                rough = mix(rough, s.rough, amount * .78);
            }
        } else if (px < .31) {
            float pitch = pan ? .217 : .314;
            float course = floor(st.y / .303);
            float x = st.x + (pan ? 0. : .5 * pitch * mod(course, 2.));
            float tile = hash12(vec2(floor(x / pitch), course) + key);
            float fade = 1. - smoothstep(.043, .208, px);
            bump.x = pan ? .31 * sin(6.28318 * (x / pitch)) * fade : 0.;
            body *= 1. - .44 * foldedJoint(st.y, .303, .017, px) - .22 * foldedJoint(x, pitch, .01, px)
                      + .32 * (tile - .5) * fade;
        }
    } else if (cover == panelRoof || cover == zincRoof) {
        float width = cover == zincRoof ? .553 : .948;
        float strip = hash12(vec2(floor(st.x / width), key.x));
        float lip = foldedJoint(st.x, width, .028, px);
        float joint = foldedJoint(st.y, 2.78, .026, px);
        float seam = foldedJoint(st.x - .055, width, .021, px);
        body *= 1. - .59 * lip + .33 * seam - .28 * joint + .23 * (strip - .5) * fine;
        bump = vec2(.48 * (lip - seam) + .046 * (strip - .5) * fine, joint * .23);
        rough += .087 * fine * (strip - .5);
    } else {
        float patchValue = hash12(floor(st * vec2(.49, .20)) + key);
        float seam = max(foldedJoint(st.x, 2.04, .029, px), foldedJoint(st.y, 5., .037, px));
        body *= 1. + fine * (.202 * (patchValue - .5) - .32 * seam);
        if (hasScans() && px < .29) {
            SurfaceScan membrane = detailScan(cover == gravelRoof ? graniteScan : concreteScan,
                                              st / 5.73 + fract(key * .431), px / 5.73);
            float amount = .49 * (1. - smoothstep(.045, .29, px));
            body *= mix(vec3(1.), membrane.color, amount);
            bump = membrane.slope * amount;
            rough = mix(rough, membrane.rough, amount);
        }
    }
    vec3 tangent = vec3(across.x, 0., across.y);
    n = normalize(n + strength * (tangent * bump.x + cross(tangent, n) * bump.y));
    return body;
}

// Attic openings have a shadowed cheek and projecting cap. Flashings
// turn up the sides and under the sill. The top row is usually narrower
// than the principal windows below it.
vec3 dormer(vec3 body, vec3 coords, float width, float px, float v) {
    if (coords.z <= 1.55 || width < 2.38 || px >= 1.38) return body;
    float amount = 1. - smoothstep(.23, 1.38, px);
    float count = max(1., floor(width / (2.9 + .78 * v)));
    float x = coords.x / width * count;
    vec2 p = vec2((fract(x) - .5) * width / count, coords.y - .475 * coords.z);
    float aa = max(.008, .56 * px);
    float centre = (floor(x) + .5) * width / count;
    amount *= smoothstep(.83, 1.28, min(centre, width - centre));
    vec2 size = vec2(.411 + .099 * v, min(.66, coords.z * .277));
    float frame = box(p, size + vec2(.12,.074), vec2(aa));
    float pane = box(p, size, vec2(aa));
    float cheek = box(p + vec2(.09, .084), size + vec2(.24, .165), vec2(.058 + aa));
    float hood = p.y - size.y - .147;
    if (v > .62) hood -= max(.0, .267 - .35 * abs(p.x));
    float head = band(hood, .083, aa) * band(p.x, size.x + .268, aa);
    float sill = band(p.y + size.y + .124, .086, aa) * band(p.x, size.x + .191, aa);
    float rail = max(band(p.x, .037, aa), band(p.y - .195, .025, aa));
    float tint = hash12(vec2(floor(x), v));
    vec3 light = mix(vec3(.025, .037, .044), vec3(.126, .149, .165), tint * tint);
    vec3 reveal = mix(vec3(.439, .418, .368), light, pane * (1. - .85 * rail));
    body *= 1. - .65 * cheek * amount;
    body = mix(body, reveal, frame * amount);
    body = mix(body, vec3(.381, .39, .387), amount * max(head, sill));
    return body;
}

vec3 rooflight(vec3 body, vec2 p, vec2 size, float value, float px) {
    float alpha = 1. - smoothstep(.24, 1.52, px);
    float aa = max(.012, .59 * px);
    float stain = box(p + vec2(.105, .21), size + .234, vec2(aa + .19));
    float skirt = box(p, size + .173, vec2(aa));
    float rim = box(p, size + .078, vec2(aa));
    float pane = box(p, size, vec2(aa));
    float bar = foldedJoint(p.x, .63, .032, px);
    vec3 trim = vec3(.412, .413, .409);
    vec3 glazing = mix(vec3(.02, .032, .04), vec3(.14, .169, .192), value);
    body *= 1. - (.49 * stain + .31 * skirt) * alpha;
    body = mix(body, trim, rim * alpha);
    return mix(body, glazing, pane * alpha * (1. - .76 * bar));
}

// Ridge rolls, lead over party walls, collected runoff in valleys and
// groups of paired roof windows break up a common roof over many plots.
vec3 pitchedDetails(vec3 body, RoofBay bay, vec2 uv, bool pans, bool gable, float px) {
    if (px >= 2.85) return body;
    float aa = max(.012, .59 * px);
    float detail = 1. - smoothstep(.61, 2.85, px);
    vec2 end = bay.halfSize - abs(bay.local);
    float joint = abs(end.x);
    float gutter = abs(end.y);
    float ridge = min(max(abs(bay.local.y), end.y - bay.end), abs(bay.end - end.y));
    if (gable) ridge = abs(bay.local.y);
    float edge = min(joint, gutter);
    float rain = 1. - smoothstep(.04, 1.11 + .27 * px, edge);
    float roll = band(ridge, .129, aa);
    body *= 1. + detail * (.27 * roll - .25 * band(ridge - .205, .085, aa)
                       - .22 * rain - .42 * band(gutter, .126, aa));
    if (!gable) {
        float wall = band(joint, .12, aa);
        float flashing = band(joint - .186, .091, aa);
        vec3 stone = pans ? vec3(.218, .136, .085) : vec3(.298, .288, .26);
        body = mix(body * (1. - .51 * flashing * detail), stone, wall * detail);
    }
    if (px < 1.52 && bay.halfSize.y > 2.18) {
        float pitch = 3.8 + 1.83 * bay.key;
        float range = floor(uv.x / pitch + .5);
        float value = hash12(vec2(range + floor(bay.key * 193.), sign(uv.y) + bay.key));
        if (value < .32 && abs(range * pitch) < bay.halfSize.x - .98) {
            vec2 p = vec2(uv.x - range * pitch, abs(uv.y) - (.46 + .13 * bay.key) * bay.halfSize.y);
            vec2 size = value < .247 ? vec2(.347, .502) : vec2(.677, .511);
            body = mix(body, rooflight(body, p, size, value * 1.69, px),
                       smoothstep(.28, .68, min(edge, ridge)));
        }
    }
    return body;
}

vec3 serviceDeck(vec3 body, RoofBay bay, float px, float edge, bool terrace, uint city) {
    if (px >= 2.63) return body;
    float aa = max(.012, .57 * px);
    float detail = 1. - smoothstep(.50, 2.63, px);
    vec2 end = bay.halfSize - abs(bay.local);
    float joint = min(end.x, end.y);
    float walkway = band(joint - .86, .382, aa);
    body *= 1. + detail * (.11 * walkway - .34 * band(joint, .076, aa)
                        - .17 * band(joint - .051, .336, aa + .206));
    if (terrace || px >= 1.52 || bay.key < .11) return body;
    // A ladder of sheet-metal ducts, filters or roof lights along one
    // side. The middle of the roof is left for the actual service core.
    vec2 p = bay.local;
    p.y -= (bay.key > .51 ? .69 : -.69) * bay.halfSize.y;
    float alpha = (1. - smoothstep(.25, 1.52, px)) * smoothstep(.19, .67, min(edge, joint));
    if (bay.key < .36 && city != japanCity) {
        vec2 size = vec2(min(2.28, .4 * bay.halfSize.x), min(.748, .18 * bay.halfSize.y));
        return mix(body, rooflight(body, p, size, bay.key, px), alpha);
    }
    float path = band(p.y + .57, .235, aa) * band(p.x, bay.halfSize.x * .74, aa);
    vec3 metal = vec3(.194, .207, .206) * (1.64 - .93 * bay.key);
    float span = 1.76 + bay.key;
    float i = floor(p.x / span + .5);
    p.x -= span * i;
    float housing = box(p, vec2(.664, .46), vec2(aa)) * (1. - step(1.5, abs(i)));
    float stain = box(p + vec2(.151, .096), vec2(.834, .65), vec2(aa + .185));
    body *= 1. - alpha * .54 * stain;
    float dark = band(p.y, .32, aa) * band(p.x, .54, aa);
    body = mix(body, metal, path * alpha);
    float fins = 1. - .51 * foldedJoint(p.x, .116, .028, px);
    return mix(body, metal * (1.32 - .85 * dark) * fins, housing * alpha);
}

vec3 roofSurface(uint kind, uint code, uint detail, uint seed, vec3 coords, float px,
                 inout float rough, inout float f0, inout vec3 n) {
    vec2 st = coords.xy;
    uint cover = coverOf(code);
    uint city = districtOf(code);
    bool apron = kind == 12u && (sectionOf(code) == slopeRoof || sectionOf(code) == mansardRoof);
    bool gable = kind == 12u && !apron;
    bool historic = cover == zincRoof || cover == slateRoof;
    vec4 frameData = unpackSnorm4x8(style.x);
    bool mansard = apron && historic && frameData.w > -.5 && (city == parisCity || city == britishCity);
    bool pans = cover == clayRoof || cover == tileRoof;
    float v = float((seed >> 20u) & 255u) / 255.;
    vec3 body = roofTint(mansard ? slateRoof : cover, v, rough, f0);
    // The firing and finish of the tiles vary by roof. A glazed blue
    // or oxblood pan in Japan retains its pigment under a white glint.
    float lot = float((seed >> 12u) & 255u) / 255.;
    if (city == japanCity && cover == tileRoof) {
        body = lot < .156 ? vec3(.033,.083,.172) :
               lot < .231 ? vec3(.148,.036,.021) :
               lot < .307 ? vec3(.044,.089,.093) : vec3(.075,.073,.081);
        body *= .68 + .75 * v;
        rough = .53 + .122 * v;
        f0 = .038;
    } else if (gable && cover == slateRoof) {
        if (city == britishCity) {
            body = mix(vec3(.039,.043,.054),vec3(.094,.094,.106),v);
            rough=.86;
            f0=.034;
        }
        if (city == northAmericaCity)
            body = mix(vec3(.056,.056,.061),vec3(.128,.111,.098),lot) * (.73+.47*v);
    } else if ((city == italyCity || city == medCity) && cover == clayRoof) {
        // Terracotta roofs contain mixtures of reused and newer pans.
        body = mix(vec3(.118,.051,.027),vec3(.282,.139,.079),v);
        body.gb *= .8+.37*lot;
    }
    if (px >= 6.) return body;
    vec2 across = normalize(frameData.xy);
    vec2 key = vec2(float(seed & 511u), float((seed >> 9u) & 511u));
    float mottling = lattice(st * .15 + key).x;
    float flow = lattice(st * vec2(.42, .07) - key).x;
    body *= 1. + (.37 * mottling + .21 * flow) * (1. - smoothstep(2., 6., px));
    if (apron) {
        // The lower pitch was parameterized by height. Rescale to the
        // true surface distance to keep slate courses the same size.
        st.y /= max(.15, length(n.xz));
        body = roofCover(body, mansard ? slateRoof : cover, st, key, across, px, .82, rough, n);
        if (mansard) body = dormer(body, coords, float(detail) * .125, px, v);
        if (frameData.w < -.5 && px < 1.52) {
            float x = floor(st.x / 3.8);
            float tint = hash12(key + x);
            float y = coords.z / max(.15, length(n.xz)) * .47;
            vec2 p = st - vec2(3.8 * (x + .5), y);
            if (tint < .37 && y > .83)
                body = rooflight(body, p, vec2(.399, .518), tint, px);
            float flashing = band(st.y, .124, px * .54 + .015);
            body = mix(body, vec3(.217, .213, .194), flashing);
        }
        return body;
    }
    bool terrace = frameData.w > .5;
    // A negative inset describes a hip on a fitted house. The two
    // triangular pitches shed rain along the long axis of the building.
    float hipCut = gable ? max(0.,-frameData.z*.5) : 0.;
    float run = max(0.,frameData.z) * 8.;
    vec2 span = max(vec2(.5), vec2(round(coords.z * 8.), float(detail)) * .125 - run);
    float edge = min(span.x - abs(st.x), span.y - abs(st.y));
    bool pitched = (historic || pans || gable) && !terrace;
    if (sectionOf(code) == mansardRoof && min(span.x, span.y) < 3.) pitched = false;
    vec2 target = pitched ? vec2(17.5 + v * 7., 11.42 + v * 4.) : vec2(19.7, 11.8);
    if (city == britishCity && pitched) target = vec2(8.72, 13.18);
    if (gable || (pitched && min(span.x, span.y) < 2.)) target = 2. * span;
    RoofBay bay = roofBay(st, span, target, key);
    float detailFade = 1. - smoothstep(2.1, 6., px);
    body *= 1. + (.51 * (bay.key - .5)) * detailFade;
    vec2 tile = st;
    if (hipCut > 0. && frameData.w < -.5) {
        tile = vec2(-tile.y,tile.x);
        across = vec2(-across.y,across.x);
    }
    if (pitched && !gable) {
        vec2 end = bay.halfSize - abs(bay.local);
        float pitch = pans ? .433 : cover == zincRoof ? .214 : .355;
        pitch *= detailFade * (.76 + .42 * bay.key);
        // A hip has four pitches. Rotate the laid courses onto the
        // short faces and soften their intersection at subpixel size.
        float hip = smoothstep(-.054 - px * .55, .054 + px * .55, end.y - bay.end);
        vec2 slope = smoothstep(-.019 - px * .55, .019 + px * .55, vec2(st.x, bay.local.y)) * 2. - 1.;
        slope *= vec2(hip, 1. - hip) * pitch;
        n.xz += mat2(across, vec2(-across.y, across.x)) * slope;
        n = normalize(n);
        tile = bay.local;
        if (hip > .5) {
            tile = vec2(-tile.y, tile.x);
            across = vec2(-across.y, across.x);
        }
    }
    // Mirror the coordinate at the ridge so the overlaps shed water on
    // either pitch. The normal map follows the same handedness.
    if (pitched && tile.y > 0.) {
        tile = -tile;
        across = -across;
    }
    body = roofCover(body, cover, tile, key, across, px, .91, rough, n);
    if (hipCut > 0.) {
        vec2 inward = span-abs(st);
        float along = max(.05,span.x*2.*hipCut);
        vec2 divider=normalize(vec2(span.y,-along));
        float seam=abs(dot(inward,divider));
        float ridge=min(seam,length(vec2(max(0.,along-inward.x),st.y)));
        float cap=band(ridge,.102,.026+px*.54)*detailFade;
        body *= 1. + cap*.58 - .36*band(ridge-.146,.053,.038+.53*px)*detailFade;
    } else if (pitched)
        body = pitchedDetails(body, bay, bay.local, pans, gable, px);
    else if (!historic && !pans) {
        bool house = frame.site.w == 1. && city == bayCity &&
                     (finishOf(code) == sidingWall || finishOf(code) == renderWall);
        body = serviceDeck(body, bay, px, edge, terrace || house, city);
    }
    float visible = 1. - smoothstep(.58, 2.2, px);
    body *= 1. - .47 * visible * band(edge - .33, .32, .08 + px * .61);
    if (gable) {
        float lip = band(edge+.008,.086,.043+px*.58);
        body *= 1. - .35 * lip * visible;
        if (city==britishCity) {
            float joint = span.x-abs(st.x);
            float flashing = band(joint-.107, .058, .031+px*.56);
            vec3 stone = mix(vec3(.246,.205,.173),vec3(.431,.389,.314),v);
            body = mix(body*(1.-.39*flashing*visible),stone,.88*band(joint,.056,.019+.54*px)*visible);
        }
    } else
        body += .103 * visible * band(edge + .02, .142, .062 + px * .58);
    return body;
}

// Small fittings retain their physical scale as the service core grows.
// Edge profiles, panels and soot must not turn a distant ridge into a
// line of white noise, so use a smooth prefilter even for the fan cages.
vec3 rooftopUnit(uint kind, uint detail, vec3 coord, float v, float px, float up, inout float rough) {
    uint type = detail & 15u;
    float width = float(detail >> 4u) * .0625;
    vec2 st = coord.xy;
    float aa = max(.005, .55 * px);
    float close = 1. - smoothstep(.085, .63, px);
    if(type==14u || type==15u) {
        uint city = detail >> 4u;
        vec3 edge = city==japanCity ? vec3(.044,.053,.071) :
                    city==italyCity || city==medCity ? vec3(.189,.065,.038) : vec3(.065,.07,.078);
        if (type==14u) {
            float joint = foldedJoint(st.x,.255,.008,px);
            return edge*(.80+.60*v)*(1.-.47*joint);
        }
        vec3 fascia = city==northAmericaCity ? vec3(.628,.607,.545) :
                      city==japanCity ? mix(vec3(.082,.071,.063),vec3(.46,.42,.38),step(.69,v)) :
                      city==britishCity ? vec3(.115,.116,.103) : vec3(.238,.206,.163);
        if(up<-.5) return .36*fascia;
        float lip=band(st.y-.83,.114,aa*5.);
        return fascia*(.83+.27*v-.39*lip*close);
    }
    if (type == 13u) {
        vec3 stone = vec3(.533, .493, .429);
        if (up > .7) return stone;
        float flute = band(abs(st.x) - .157, .024, aa);
        float course = foldedJoint(st.y, .86, .024, px);
        return stone * (1. - close * (.35 * flute + .18 * course));
    }
    if (type == 12u) {
        vec3 zinc = mix(vec3(.275, .298, .319), vec3(.541, .528, .503), v);
        if (up > .7) return zinc;
        float louvers = foldedJoint(st.y, .139, .052, px);
        float brace = foldedJoint(st.x, .946, .072, px);
        float trim = band(coord.z - .9, .052, .017 + aa);
        return zinc * (1. - .43 * close * louvers + .214 * brace + .21 * trim);
    }
    if (type == 11u) {
        vec2 size = vec2(width, coord.z);
        vec3 flashing = vec3(.261, .253, .231);
        return up > .7 ? rooflight(flashing, st * size, size - .14, v, px) : flashing;
    }
    if (type == 4u) {
        // Weathered cedar staves and the iron hoops of a rooftop tank.
        float stave = hash12(vec2(floor(st.x * 8.), v));
        float hoop = foldedJoint(st.y, .147, .009, px * .33);
        float run = lattice(st * vec2(5.3, .46) + v).x;
        vec3 cedar = mix(vec3(.054, .047, .039), vec3(.265, .196, .133), v);
        cedar *= .83 + .17 * smoothstep(.047, .62, st.y);
        return cedar * (1. - .82 * hoop + close * (.35 * (stave - .5) + .32 * run));
    }
    if (type == 5u || type == 6u) {
        rough = .52;
        return type == 5u ? vec3(.109, .119, .126) : vec3(.034, .037, .038);
    }
    if (type == 3u) {
        rough = .68;
        vec3 pot = mix(vec3(.241, .068, .019), vec3(.482, .162, .056), v);
        if (up > .7)
            pot *= .125 + .875 * smoothstep(.61 - aa, .87 + aa, length(st));
        else {
            float corner = abs(st.x) / width;
            pot *= .73 + .31 * cos(corner * 1.93) + .29 * band(coord.z - .87, .052, aa * 2.);
        }
        return pot;
    }
    if (type == 1u || type == 2u || type == 10u) {
        vec3 stone = type == 10u ? mix(vec3(.128,.067,.041),vec3(.299,.187,.128),v)
                                : mix(vec3(.199,.18,.151),vec3(.452,.405,.352),v);
        if (type == 2u)
            return mix(vec3(.199, .194, .183), stone, .39);
        if (up > .7) return .72 * stone;
        float shade = lattice(st * vec2(4., 1.22) + v).x;
        float soot = smoothstep(.67, .92, coord.z) * (.21 + .38 * shade);
        stone *= .96 - soot - .28 * close * band(coord.z - .958, .028, aa * .41);
        if (type == 10u && px<.31) {
            vec2 bond=st;
            bond.x+=.111*mod(floor(st.y/.081),2.);
            float bed = max(foldedJoint(st.y,.081,.007,px),foldedJoint(bond.x,.222,.008,px));
            float brick=hash12(floor(bond/vec2(.222,.081))+v);
            stone *= 1.+.32*(brick-.5)*(1.-smoothstep(.034,.18,px));
            stone = mix(stone,vec3(.209,.165,.125),.62*bed);
        }
        return stone;
    }
    rough = .62;
    vec3 body = mix(vec3(.142, .154, .157), vec3(.438, .435, .403), v);
    if (up > .7) {
        vec2 size = vec2(width, coord.z);
        float edge = min((1. - abs(st.x)) * width, (1. - abs(st.y)) * coord.z);
        vec2 p = st * size;
        body *= 1. - .53 * band(edge - .108, .039, aa) + .11 * band(edge, .041, aa);
        if (kind == 15u) {
            float radius = length(st);
            float filterM = aa / width;
            float fan = band(radius, .718, filterM);
            float grille = max(foldedJoint(st.x, .14, .026, px / width),
                              foldedJoint(st.y, .14, .026, px / width));
            float hub = band(radius, .155, filterM);
            vec3 motor = body * (.126 + .171 * grille + .36 * hub);
            body = mix(body, motor, fan);
            body += band(radius - .733, .038, filterM) * .073;
        } else if (type == 7u) {
            body *= 1. - .48 * max(foldedJoint(p.x, 1.225, .022, px), foldedJoint(p.y, 1.225, .021, px));
        } else {
            float panel = max(foldedJoint(p.x, .92, .021, px), foldedJoint(p.y, 3.74, .027, px));
            body *= .77 - .38 * panel;
            if (min(size.x, size.y) > 1.72 && px < .81) {
                vec2 d = p + .25 * size;
                float seal = box(d + vec2(.066), vec2(.685, .775), vec2(aa + .06));
                float hatch = box(d, vec2(.568, .664), vec2(aa));
                body *= 1. + close * (1.13 * hatch - .56 * seal);
            }
        }
    } else {
        vec2 p = st;
        float run = lattice(st * vec2(4.27, .34) + v).x;
        float rail = band(coord.z - .935, .029, aa * .46);
        float foot = band(coord.z, .07, aa * .46);
        float panel = foldedJoint(st.x, .928, .024, px);
        body *= 1. + close * (.22 * run - .36 * panel + .23 * rail) - .41 * foot;
        if (type == 7u) {
            body *= .82 - .32 * foldedJoint(st.x, .614, .027, px);
        } else {
            float widthM = max(.01, width - .127);
            float grille = band(st.x, widthM, aa) * band(coord.z - .51, .343, aa * .72);
            float vent = foldedJoint(st.y, .114, .032, px);
            float rib = foldedJoint(st.x, 1.14, .032, px);
            float strength = kind == 15u || type == 8u ? .91 : .58;
            body *= 1. - strength * grille * (.63 + .32 * vent - .43 * rib);
            if (width > 1.76 && kind != 15u && px < .79) {
                vec2 handle = p - vec2(.41 * width, .947);
                float door = box(handle, vec2(.547, .984), vec2(aa));
                float jamb = box(handle, vec2(.478, .944), vec2(aa));
                vec3 leaf = vec3(.092, .102, .104) * (.318 + .84 * jamb);
                body = mix(body, leaf, close * door);
            }
        }
    }
    return body;
}
#endif
