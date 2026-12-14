#ifndef FROG_AIRSIDE
#define FROG_AIRSIDE
// All wavelengths here are metres on the surveyed concourse or aircraft.
// Analytic filtering holds thin lit bands together on a distant approach.
float gateLine(float d, float halfWidth, float texel) {
    float span = max(.005, texel);
    return clamp((min(d + span, halfWidth) - max(d - span, -halfWidth)) / (2. * span), 0., 1.);
}
float gateCycle(float d, float pitch) {
    return d - pitch * round(d / pitch);
}
vec3 cabinNormal(vec3 axis, vec3 st) {
    vec3 radial = vec3(axis.z * cos(st.x), sin(st.x), -axis.x * cos(st.x));
    return radial * sqrt(max(0., 1. - st.z * st.z)) + axis * st.z;
}
void terminalFinish(uint kind, vec2 p, float texel, vec3 n, vec3 ray, float night, inout vec3 paint,
                    inout vec3 tint, inout float glass, inout vec3 inside, inout float gloss,
                    inout float specular, inout vec3 emission, inout float reflectance, inout float ao) {
    float aa = max(.003, texel * .55);
    float fine = 1. - smoothstep(.17, 1.55, texel);
    if (kind == 47u) {
        uint detail = style.x >> 24u;
        if (detail >= 128u) {
            float chord = float(detail & 63u) * .25;
            if (detail >= 192u)
                p.x = chord - p.x;
            float span = gateCycle(p.y, 2.11);
            float leading = gateLine(p.x - .466, .421, aa);
            float flap = gateLine(p.x / chord - .883, .131, aa / chord);
            float seams = max(gateLine(p.x - .861, .018, aa), gateLine(p.x - .752 * chord, .023, aa));
            seams = max(seams, gateLine(span, .016, aa));
            paint = mix(paint, vec3(.546, .592, .617), leading * .73);
            paint *= 1. - flap * .22 - seams * .57 * fine;
        } else if (detail > 0u) {
            // Geometry follows the fin outline. The sweep of a stripe
            // varies between fleets and meets the stripe on the tail cone.
            float variant = float(detail);
            float edge = gateLine(p.x - .887, .026, aa);
            float level = p.y - (.69 + .061 * variant) * p.x;
            float slope = level - p.y * p.y * .022 - 1.28;
            float sheen = smoothstep(-aa, .57 + aa, slope);
            float echo = gateLine(slope + .293, .091, aa);
            float flash = gateLine(slope - 1.209, .38, aa);
            vec3 skyBlue = vec3(.283, .498, .635);
            vec3 bright = detail == 7u   ? vec3(.451, .031, .068)
                          : detail == 4u ? vec3(.986, .473, .087)
                          : detail == 3u ? vec3(.772, .513, .2)
                                         : skyBlue;
            paint = mix(paint, bright, .761 * sheen);
            paint = mix(paint, vec3(.76, .78, .776), max(echo * .83, flash * .69));
            paint *= 1. - edge * .578;
        }
        // The tricolour on the fin carries the same polyurethane finish
        // as the fuselage. Broad overhead light leaves a darker belly.
        float fill = smoothstep(-.76, .38, n.y);
        ao *= .62 + .44 * fill;
        specular = .22;
        gloss = .49;
        emission = paint * vec3(.107, .094, .071) * night * (.22 + .78 * fill);
        return;
    }
    if (kind == 48u) {
        // Distances along and around the skin. The four models share the
        // same longitudinal stations but use a common physical seat pitch.
        const vec2 size[4] = vec2[](vec2(.851, .825), vec2(1.), vec2(1.164, 1.), vec2(1.706, 1.533));
        vec2 scale = size[style.x & 3u];
        float z = p.y;
        float angle = abs(p.x - 1.57079633);
        float arc = (1.57079633 - angle) * 1.97;
        float cabin = smoothstep(3., 6.2, z) * (1. - smoothstep(31., 36., z));
        float sky = smoothstep(-.87, .57, n.y);
        vec3 dye = paint;
        paint = mix(vec3(.43, .447, .462), vec3(.769, .776, .765), sky);
        float swatch = float((style.x >> 8u) & 255u) / 255.;
        float lift = smoothstep(19., 40., z);
        float waist = arc + .339 + .59 * swatch - lift * lift * (1.46 + 1.81 * swatch);
        float stripe = gateLine(waist, .045 + .163 * swatch + .684 * lift, aa);
        stripe += gateLine(waist + .29 + .137 * swatch + .538 * lift, .031, aa);
        stripe *= smoothstep(1.4, 6.6, z);
        float wrap = smoothstep(32.8 - aa, 33.1 + aa, z + arc * (.6 + swatch));
        paint = mix(paint, dye, .933 * max(wrap, clamp(stripe, 0., 1.)));
        float litRow = 0.;
        float occupied = 0.;
        float flightdeck = 0.;
        if (texel < 1.41) {
            // Three wraparound cockpit panes per side. Separate corner
            // posts stay on the surface as the body tapers to the radome.
            float a = angle * angle;
            float front = 1.078 + 1.295 * a - z;
            float visor = max(max(front, z - 2.073 - 2.161 * a),
                              max(.023 - angle, angle - 1.223 + .038 * (z - 3.)) * 1.77);
            visor = max(visor, z - 3.878 + .34 * (angle - 1.18));
            float pillar = angle - .678 + .093 * (z - 2.);
            float posts =
                max(gateLine(pillar, .024, aa * .68), gateLine(z - 3.171 - .251 * (angle - .92), .039, aa));
            flightdeck = (1. - smoothstep(-aa, aa, visor)) * (1. - posts);
            float seals = gateLine(visor - .027, .024, aa);
            float wiper = gateLine(front - .072 + .111 * angle, .017, aa) * gateLine(angle - .36, .247, aa);
            paint *= 1. - .436 * seals - .781 * wiper;

            // Recessed cabin windows and pressure door outlines.
            float door = min(abs(z - 5.417), min(abs(z - 17.), abs(z - 28.533))) * scale.x;
            if ((style.x & 3u) == 3u)
                door = min(door, min(abs(z - 10.48), abs(z - 23.76)) * scale.x);
            float rim = length(max(vec2(door, abs(arc - .173) * scale.y) - vec2(.369, .853), 0.)) - .168;
            float doorSkin = 1. - smoothstep(-aa, aa, rim);
            float latch = gateLine(door - .341, .041, aa) * gateLine(arc - .103, .079, aa);
            float sill = gateLine(door, .349, aa) * gateLine(arc + .827, .021, aa);
            float mark = gateLine(door - .364, .086, aa) * gateLine(arc - .681, .012, aa);
            paint *= 1. - .614 * gateLine(rim, .023, aa) - .637 * latch - .597 * sill;
            paint = mix(paint, vec3(.417, .036, .038), mark);
            float seat = z * scale.x / .811;
            vec2 q = vec2(gateCycle(seat, 1.) * .811, arc * scale.y - .313);
            float profile = length(max(abs(q) - vec2(.069, .121), vec2(0.)));
            float pane = 1. - smoothstep(.094 - aa, .094 + aa, profile);
            float row = gateLine(arc * scale.y - .31, .227, aa);
            float reach = 1. - smoothstep(.098, .62, texel);
            pane = mix(.337 * row, pane, reach);
            float doorPane = gateLine(door, .107, aa) * gateLine(arc * scale.y - .479, .144, aa);
            litRow = mix(cabin * pane, doorPane, doorSkin);
            occupied = smoothstep(.21, .66, hash12(vec2(floor(seat + .5), swatch)));
            float trim = gateLine(profile - .104, .017, aa);
            paint *= 1. - .324 * trim * reach * cabin * (1. - doorSkin);
            float cone = z - .898 + .317 * cos(angle);
            float split = gateLine(cone, .017, aa);
            float pitot = gateLine(arc - .033, .038, aa) * gateLine(z - 2.212, .141, aa);
            float panel = gateLine(gateCycle(z, 3.38), .012, aa);
            paint *= 1. - .119 * panel - .29 * split - .534 * pitot;
            paint *= .971 + .032 * smoothstep(.17, .56, cone) + .017 * lattice(p * 2.31).x;
        }
        glass = clamp(flightdeck * .974 + litRow * .924, 0., 1.);
        tint = vec3(.018, .031, .043);
        reflectance = .203;
        specular = .17;
        gloss = .39;
        ao *= .71 + .33 * sky;
        vec3 light = vec3(.124, .105, .083) * (1. - .41 * smoothstep(8., 34., z)) * (.11 + .89 * sky);
        emission = night * (paint * light * (1. - .967 * glass) + vec3(.408, .314, .173) * litRow * occupied);
        emission += night * flightdeck * vec3(.0013, .0021, .0027);
        return;
    }
    if (kind == 49u) {
        uint number = style.x >> 24u;
        float lettering = 0.;
        if (number == 255u) {
            // Paint the sign directly onto the glazing. This keeps early
            // depth testing enabled for every other object in the city.
            const uint title[27] = uint[](51u, 33u, 46u, 0u, 38u, 50u, 33u, 46u, 35u, 41u, 51u, 35u, 47u, 0u,
                                          41u, 46u, 52u, 37u, 50u, 46u, 33u, 52u, 41u, 47u, 46u, 33u, 44u);
            vec2 q = vec2((p.x - 44.) / 2.56 + 13.5, (8.17 - p.y) / 4.18);
            if (q.x >= 0. && q.x < 27. && abs(q.y) < .5) {
                uint cell = title[int(q.x)];
                vec2 start = 64. * vec2(cell % 16u, cell / 16u);
                float shift = cell == 41u ? 15. : 23.;
                vec2 at = start + vec2(shift, 29.) + 39. * vec2(fract(q.x) - .5, q.y);
                float sdf = textureLod(shopFont, at / vec2(1024., 512.), 0.).r - .5;
                float pen = clamp(texel * .47, .038, .49);
                lettering = smoothstep(-pen, pen, sdf);
            }
        } else if (number != 0u) {
            // The gate board reuses the city type atlas. Concourse letters
            // belong to SFO. Haneda labels its gates numerically.
            uint letter = (style.x >> 16u) & 255u;
            int digits = number > 99u ? 3 : number > 9u ? 2 : 1;
            int count = digits + int(letter != 0u);
            vec2 uv = vec2((p.x - 1.66) / .91 + .5 * float(count), (.91 - p.y) / 1.48);
            float ink = 0.;
            if (uv.x >= 0. && uv.x < float(count) && abs(uv.y) < .5) {
                int i = count - 1 - int(uv.x);
                uint c = i == digits ? letter : 48u + (number / (i == 2 ? 100u : i == 1 ? 10u : 1u)) % 10u;
                c -= 32u;
                vec2 start = 64. * vec2(c % 16u, c / 16u);
                vec2 at = start + vec2(23., 29.) + 39. * vec2(fract(uv.x) - .5, uv.y);
                float sdf = textureLod(shopFont, at / vec2(1024., 512.), 0.).r - .5;
                float pen = clamp(1.64 * texel / .91, .036, .49);
                ink = smoothstep(-pen, pen, sdf);
            }
            vec3 yellow = vec3(.949, .586, .075), black = vec3(.013, .021, .023);
            if (letter == 84u) {
                float side = number == 1u ? 1. : -1.;
                float u = (p.x - 1.66) * side;
                float a = gateLine(u - 1.27 + abs(p.y - .91), .091, aa) * gateLine(p.y - .91, .307, aa);
                paint = mix(vec3(.017, .077, .276), vec3(.773, .81, .805), max(ink, a));
            } else
                paint = mix(black, yellow, letter == 0u ? ink : 1. - ink);
            emission = paint * night * .69;
            return;
        }
        vec2 pitch = vec2(1.76, 3.78);
        vec2 cell = floor(p / pitch);
        vec2 q = p - cell * pitch;
        vec2 gap = min(q, pitch - q);
        float bars = max(gateLine(gap.x, .052, aa), gateLine(gap.y, .082, aa));
        bars = max(bars, gateLine(gateCycle(p.x, 10.56), .119, aa));
        float pane = mix(.857, 1. - bars, fine);
        float tenant = hash12(vec2(floor(cell.x / 4.), cell.y));
        float light = hash12(cell + 33.);
        float ceiling = gateLine(q.y - 3.22, .085, aa);
        float centre = gateLine(gateCycle(p.x, 7.04), 1.106, aa);
        float shop = gateLine(q.y - .95, .53, aa) * centre;
        float band = mix(.316, .113 + .42 * shop + 1.84 * ceiling, fine);
        vec3 roomLight = vec3(.348);
        if (texel < .88 && abs(n.y) < .75)
            roomLight = room(fract(p / vec2(7.04, 3.78)), ray, n, tenant, texel * .38);
        inside = pane * roomLight * vec3(.113, .103, .093);
        glass = pane * (1. - lettering);
        reflectance = .344 + .117 * light;
        tint = mix(paint * .69, vec3(.036, .074, .094), .316);
        paint = mix(vec3(.247, .261, .281), vec3(.008, .012, .013), lettering);
        gloss = .45;
        float busy = .166 + .712 * smoothstep(.13, .61, tenant) + .326 * light;
        vec3 fluorescent = mix(vec3(.318, .143, .047), vec3(.23, .227, .192), tenant);
        emission = night * (fluorescent * glass * busy * (band * .59 + roomLight * .49) + paint * .035);
        if (number == 255u) {
            // Frosted signing glass above the departures road. A line of
            // close-spaced uplights washes the walls and fades at the truss.
            float x = gateCycle(p.x - 2., 4.003);
            float light = .42 + .58 * exp(-x * x / (.065 + .069 * p.y * p.y));
            float wash = exp(-p.y * .123) * (.62 + .39 * light);
            float u = gateCycle(p.x - 44., 3.684), v = gateCycle(p.y - 2.65, 1.567);
            float seam = max(gateLine(v, .039, aa), gateLine(u, .019, aa));
            float clip = gateLine(abs(u) - .109, .037, aa) * gateLine(v, .119, aa);
            float trim = gateLine(v - .089, .027, aa) + clip;
            float join = 1. - .723 * seam + .566 * trim;
            float variance = hash12(floor(vec2(p.x / 3.684, p.y / 1.567) + .455));
            vec3 face = vec3(.206, .272, .286) * join * (.858 + .259 * variance);
            float upper = smoothstep(11.86, 12.52, p.y);
            paint = mix(face, vec3(.009, .01, .013), lettering);
            glass *= .12 + .38 * upper;
            vec3 color = mix(vec3(.116, .078, .407) * wash, vec3(.081, .068, .063), upper);
            emission = night * color * join * (1. - .957 * lettering) * (.92 + .16 * variance);
        }
        return;
    }
    if (kind == 52u) {
        uint finish = style.x >> 24u;
        float height = p.y;
        float grit = lattice(p * .59).x;
        if (finish == 0u) {
            // Recessed roll-up shutters, wall vents, bollards and
            // spill under the projecting floor plate of a concourse.
            float bay = floor(p.x / 9.88);
            float seed = hash12(vec2(bay, 4.62));
            float arch = gateLine(gateCycle(p.x - 4.94, 9.88), 2.761, aa);
            float opening = arch * gateLine(height - 2.99, 2.131, aa);
            float roll = gateLine(gateCycle(height, .207), .014, aa);
            float stripe = gateLine(height - 2.818, .127, aa);
            float metal = mix(1., .25 + .44 * seed, opening) - roll * opening * .18 * fine;
            paint *= metal * (.63 + .28 * seed + .25 * grit);
            float pier = gateLine(gateCycle(p.x, 9.88), .381, aa);
            paint = mix(paint, vec3(.413, .376, .31), pier);
            paint = mix(paint, vec3(.081, .132, .163), stripe * opening * .81);
            float light =
                gateLine(gateCycle(p.x - 4.94, 9.88), .801, aa) * gateLine(height - 5.319, .062, aa);
            float pool = gateLine(height - 4.82, 1.61, aa) * arch;
            emission = night * (paint * (.124 + .31 * pool) + vec3(.78, .648, .416) * light);
            ao *= .66 + .28 * gateLine(height - 3.226, 1.89, aa);
        } else {
            float run = finish == 4u ? p.y : p.x;
            float seam = gateLine(gateCycle(run, finish == 3u ? 3.711 : 1.221), .017, aa);
            float belt = gateLine(gateCycle(height, 1.88), .016, aa);
            float ribs = gateLine(gateCycle(run, .217), .021, aa);
            if (finish == 3u)
                ribs = 0.;
            paint *= .95 + .218 * grit - fine * (.54 * seam + .22 * belt + .24 * ribs);
            if (finish == 2u) {
                float strap = gateLine(gateCycle(p.x - .21, 1.96), .038, aa);
                paint *= 1. - .86 * strap;
                float card = gateLine(p.x - .68, .244, aa) * gateLine(height - .917, .152, aa);
                paint = mix(paint, vec3(.04, .093, .112), card);
            }
            emission = paint * night *
                       (finish == 5u   ? vec3(.122, .067, .04)
                        : finish == 3u ? vec3(.027, .026, .031)
                                       : vec3(.068, .061, .051));
            specular = .071;
            if (finish == 6u)
                emission = night * paint * vec3(.144, .101, .459);
            if (finish == 7u) {
                // Partly open parking decks. Distinctive horizontal slits
                // behind the slab edges stay legible at approach distance.
                float band = gateCycle(p.y - .89, 3.349);
                float slot = gateLine(band, .123, aa) * gateLine(gateCycle(p.x, 5.62), 1.907, aa);
                float bay = hash12(floor(p / vec2(5.62, 3.349)));
                vec3 color = mix(vec3(.478, .276, .124), vec3(.307, .343, .333), bay);
                emission = night * color * (.047 + .177 * bay + slot * .956);
            }
        }
        return;
    }
    if (kind == 53u) {
        float width = float(style.x >> 24u);
        // The domestic deck at SFO follows radial parking aisles.
        float a, t, flood = .47;
        if (width == 0.) {
            float angle = atan(p.y, p.x);
            float radius = length(p);
            a = gateCycle(radius - 36., 11.);
            t = round((radius - a) * 6.28318531 / 2.91) * angle * (2.91 / 6.28318531);
            float arm = gateCycle(angle, .39269908);
            vec2 middle = vec2(arm * radius, radius - 77.847);
            vec2 rim = vec2((abs(arm) - .19634954) * radius, radius - 117.5);
            float pool = exp(-min(dot(rim, rim), dot(middle, middle)) * .0041);
            flood = .53 + .89 * pool + .58 * exp(-.008 * (radius - 26.) * (radius - 26.));
        } else {
            a = gateCycle(p.y - .5 * width, width * .17);
            t = p.x;
        }
        float stall = gateLine(a, 2.366, aa);
        float paintLine = gateLine(gateCycle(t - 1.455, 2.91), .07, aa) * stall;
        float stain = lattice(p * .231).x;
        float fineDust = lattice(p * 2.38).x;
        paint *= .94 - .113 * stall + .51 * stain + .19 * fineDust * fine;
        paint = mix(paint, vec3(.589, .57, .457), paintLine * .814);
        float lamp = gateLine(gateCycle(t, 26.41), 5.37, aa);
        emission = night * paint * vec3(.321, .253, .184) * flood * (.89 + lamp * .38);
        return;
    }
    if (kind == 50u) {
        vec2 panel = floor(p / vec2(4., 12.));
        float oil = hash12(panel);
        float ridges = gateLine(gateCycle(p.x, .628), .019, aa);
        float fold = max(gateLine(gateCycle(p.x, 4.), .016, aa), gateLine(gateCycle(p.y, 12.), .024, aa));
        float mottling = lattice(p * .17).x;
        float stain = gateLine(gateCycle(p.y, 12.) + .15, .22, aa);
        paint *= .92 + .116 * oil + .21 * mottling - fine * (.39 * fold + .20 * ridges + .083 * stain);
        specular = .095;
        emission = paint * night * vec3(.017, .019, .021);
        return;
    }
    // The upper bytes carry width, occupancy and yaw. The lower bytes
    // distinguish the civil fleet, high mast and district at this stand.
    uint traits = style.x >> 24u;
    uint flags = (style.x >> 8u) & 255u;
    float id = float(style.x & 255u);
    float r = float(traits & 127u) * .5;
    bool full = (traits & 128u) != 0u;
    bool mast = (flags & 8u) != 0u;
    bool tokyo = (flags & 16u) != 0u;
    float x = p.x - r;
    float y = p.y;
    float broad = (flags & 7u) == 4u ? 1. : 0.;
    float tread = abs(x) - (3.67 + 2.71 * broad);
    vec2 joints = vec2(gateCycle(x, 5.86), gateCycle(y, 5.86));
    float seam = max(gateLine(joints.x, .021, aa), gateLine(joints.y, .021, aa));
    float dust = lattice(p * .17 + id).x;
    float grain = lattice(p * 4.73).x;
    float slab = hash12(floor((p + 2.93) / 5.86) + id);
    float rubber = exp(-tread * tread * .33) * smoothstep(19., 39., y);
    rubber += .74 * exp(-x * x * .33) * smoothstep(16., 22., y);
    paint = tokyo ? vec3(.158, .152, .142) : vec3(.163, .158, .147);
    paint *= .913 + .149 * slab + .35 * dust + .28 * grain * fine - .43 * seam - .243 * rubber;
    float lane = gateLine(y - 6.14, 4.21, aa);
    float dash = gateLine(gateCycle(x, 6.1), 1.53, aa);
    paint *= 1. - .41 * lane;
    float white = max(gateLine(abs(y - 6.14) - 3.98, .107, aa), dash * gateLine(y - 6.14, .09, aa));
    float edge = r - 2.33;
    float barrier = gateLine(abs(x) - edge, .107, aa);
    float clearance = gateLine(y - 12.67, .121, aa);
    float keep = gateLine(gateCycle(y + x, 1.8), .191, aa) * gateLine(abs(x) - edge + 1.52, 1.52, aa);
    float stripe = max(clearance, max(.79 * keep, barrier)) * smoothstep(10., 11., y);
    float amber = gateLine(x, .12, aa) * smoothstep(14., 15., y);
    float stop = gateLine(gateCycle(y - 15.82, 3.61), .089, aa) * gateLine(y - 21., 6., aa);
    amber = max(amber, gateLine(x, 1.47, aa) * stop);
    float wear = clamp(.917 + .19 * dust + grain * .58 * fine, .29, .93);
    // A black keyline surrounds the lead-in stripe and nose-wheel stops.
    paint *= 1. - .73 * gateLine(x, .246, aa) * smoothstep(14., 15., y);
    vec2 pad = abs(vec2(x + .63 * r, y - 22.1)) - vec2(2.71, 6.13);
    white = max(white, gateLine(max(pad.x, pad.y), .09, aa));
    paint = mix(paint, vec3(.534, .524, .485), white * wear);
    paint = mix(paint, vec3(.481, .049, .029), stripe * wear);
    paint = mix(paint, vec3(.796, .431, .043), amber * wear);
    float shadow = 1.;
    if (full) {
        vec2 q = vec2(x, y - 39. - 13. * broad) / vec2(3.65 + 1.55 * broad, 22. + 11. * broad);
        float belly = exp(-dot(q, q) * 1.25);
        q = vec2(x, y - 34. - 10. * broad - .51 * abs(x)) / vec2(13. + 13. * broad, 5. + 2. * broad);
        float wing = exp(-dot(q, q) * .85);
        shadow = 1. - .63 * belly - .29 * wing;
        vec2 carts = vec2((x + .632 * r) * .826, (y - 23.) * .221);
        shadow *= 1. - .49 * exp(-dot(carts, carts));
    }
    shadow *= .43 + .57 * smoothstep(0., 16., y);
    paint *= shadow;
    vec2 pole = vec2(-.854 * r, 12.64);
    vec2 offset = vec2(abs(x) - .623 * r, y - 21.);
    float distanceToLight = dot(offset, offset);
    vec3 lamp = tokyo ? vec3(1., .914, .785) : vec3(1., .812, .576);
    emission = paint * lamp * (.029 + (mast ? .413 : .315) * exp(-distanceToLight * .00123)) * night;
    float wet = weatherRain() * clamp(.694 + .58 * dust + .33 * grain * fine, 0., 1.);
    if (wet > .001) {
        // Reflect the real mast and the first lit storey across wet
        // concrete in the apron chart, without a second scene capture.
        float yaw = float((style.x >> 16u) & 255u) * .0245436926;
        vec2 aft = vec2(sin(yaw), cos(yaw));
        vec3 reflected = vec3(dot(ray.xz, vec2(-aft.y, aft.x)), abs(ray.y), dot(ray.xz, aft));
        if (mast && night > 0.) {
            vec3 source = normalize(vec3(pole.x - x, 22., pole.y - y));
            float align = max(0., dot(reflected, source));
            emission += night * wet * shadow * lamp * (pow(align, 380.) + .242 * pow(align, 51.));
        }
        if (reflected.z < -.03 && night > 0.) {
            vec2 at = vec2(x, 0.) - reflected.xy * y / reflected.z;
            float band = gateLine(at.y - 10.21, 4.61, aa + 2.);
            float shop = hash12(vec2(floor(at.x * .125), id));
            emission += lamp * night * wet * band * (.031 + .116 * shop) * shadow;
        }
        glass = wet * (.07 + .51 * pow(1. - abs(ray.y), 2.));
        tint = paint * .52;
        reflectance = .144;
    }
    specular = .024;
}
#endif
