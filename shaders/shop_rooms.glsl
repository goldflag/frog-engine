#ifndef FROG_SHOP_ROOMS
#define FROG_SHOP_ROOMS
#include "room_atlas.glsl"

// A continuous interior seen through adjacent panes. Work in metres with
// the origin at the bottom corner of the shop. The shop's rear and near
// display both move with the ray, never with the camera clock.
// A tinted display plane in front of a separately projected room. Tiny
// fixtures fade with footprint before the room drops out at street LOD.
vec3 displayCase(vec2 q, vec3 wall, vec3 lamp, uint fit, float s, float aa) {
    float above = q.y;
    if (fit == 0u) {
        // Labelled bottles in the counter case. The gap above each
        // shoulder is just as important as the narrow neck.
        float cell = floor(q.x * 6.8);
        float pick = hash12(vec2(cell, s));
        float base = .75 + .17 * s;
        float height = .21 + .14 * pick;
        float u = fract(q.x * 6.8) - .5;
        float y = above - base;
        float radius = .265 - .184 * smoothstep(.53 * height, .78 * height, y);
        float bottle = stroke(u, radius, aa * 5.) * stroke(y - .5 * height, .5 * height, aa);
        float label = stroke(y - .29 * height, .046, aa);
        vec3 glass = mix(vec3(.012, .021, .01), vec3(.034, .013, .006), pick) + label * lamp * .104;
        vec3 col = mix(wall, glass, bottle);
        col = mix(col, vec3(.016, .012, .009), 1. - smoothstep(-aa, aa, y));
        return col + .16 * lamp * stroke(y, .015, aa);
    }
    if (fit == 1u) {
        // Cafe tables, inset apron, and a small shaded reading light.
        float center = fract(q.x * .58) - .5;
        float y = above - .76;
        float top = stroke(y, .031, aa) * stroke(center, .27, aa);
        float foot = stroke(center, .027, aa) * step(y, 0.);
        float leg = stroke(center - .085, .009, aa) * stroke(y - .15, .159, aa);
        vec3 col = mix(wall, vec3(.022, .014, .009), max(max(foot, top), leg));
        float shade = rectangle(vec2(center - .085, y - .32),
                                vec2(.073 - .084 * clamp(y - .26, .0, .12), .073), .015, aa);
        return mix(col, lamp * .46, shade);
    }
    if (fit == 2u) {
        // Leather goods on isolated plinths, staggered even in a long run
        // of windows. Handles stand proud against a matte rear curtain.
        float ix = floor(q.x);
        float r = hash12(vec2(ix, s * 7.));
        vec2 a = vec2(fract(q.x) - .5, above);
        float shelf = .74 + .51 * r;
        a.y -= shelf;
        vec3 stone = mix(vec3(.14, .125, .096), vec3(.025, .021, .019), s);
        float support = rectangle(a + vec2(0., .49), vec2(.32, .49), .015, aa);
        vec3 col = mix(wall, stone * (.94 + a.x * .55), support);
        vec2 bag = vec2(a.x, a.y - .124);
        float leather = rectangle(bag, vec2(.169 - .078 * bag.y, .123), .033, aa);
        float handle = stroke(length((bag - vec2(.0, .114)) * vec2(1.18, 1.)) - .103, .011, aa);
        vec3 material = mix(vec3(.008, .011, .012), vec3(.143, .045, .017), r * r);
        material *= .81 - .26 * stroke(bag.y - .032, .014, aa) + bag.y;
        material += lamp * .19 * rectangle(bag - vec2(.0, .024), vec2(.026, .019), .003, aa);
        return mix(col, material, max(handle, leather));
    }
    // A long reception desk with a recessed footlight and individual
    // monitor silhouettes. Leave the entrance side open.
    float edge = smoothstep(.18, .20, fract(q.x * .18));
    float top = .97 + .16 * s;
    float desk = (1. - smoothstep(top - aa, top + aa, above)) * edge;
    vec3 oak = vec3(.057, .034, .018) * (.88 + .14 * cos(39. * q.x));
    vec3 col = mix(wall, oak, desk);
    float screen = rectangle(vec2(fract(q.x * .47) - .5, above - top - .13), vec2(.123, .133), .018, aa);
    return mix(col, vec3(.008), screen * edge) + lamp * .113 * edge * stroke(above - top, .02, aa);
}

// Nearby bays share a merchandising layout with a clear path through
// the actual doorway. Group narrow office panes into a single display.
// Display numbers follow tools/room_displays.py and Front::shopSeed.
vec3 displayLayer(vec2 q, vec3 col, uint item, uint related, float door, float pitch, float width,
                  float pixel, vec3 lamp, float variant) {
    float left = door * pitch, right = left + pitch;
    bool before = q.x < left;
    if (!before && q.x < right)
        return col;
    float span = before ? left : width - right;
    if (span < .3)
        return col;
    float bays = max(1., floor(span / 2.46 + .46));
    float stride = span / bays;
    float x = before ? left - q.x : q.x - right;
    // The first display after the door continues the row from the
    // other side instead of duplicating it across the entry.
    uint count = before || door == 0. ? 0u : uint(max(1., floor(left / 2.46 + .46)));
    uint order = uint(floor(x / stride)) + count;
    uint model = item;
    if (order > 0u)
        model = order > 3u ? 11u : (related >> (8u * (order - 1u))) & 255u;
    float offset = (fract(x / stride) - .5) * stride;
    if (!before)
        offset = -offset;
    float placement = hash12(vec2(float(order), variant));
    if (placement < .48)
        offset = -offset;
    float extent = clamp(stride * (.94 + .13 * placement), 1.88, 2.76);
    float foot = model <= 3u || model == 10u || model == 16u ? .101 : .0;
    vec2 st = vec2(.5 + offset / min(extent, stride), .958 - (q.y - foot) / extent);
    vec4 fg = roomProps(st, model, pixel, extent);
    vec3 lit = fg.rgb * lamp * (.31 + .247 * placement);
    return col * (1. - fg.a) + lit;
}

vec3 shopRoom(vec2 p, vec2 slope, uint seed, float texel, bool door) {
    uint identity = (seed & 0x3ff8ffffu) * 0x9e3779b9u;
    float s = float(identity >> 24u) / 255.;
    uint item = (seed >> 8u) & 31u;
    uint related = tableLane(shop.displays[item >> 2u], item & 3u);
    uint fit = related >> 24u;
    float entrance = float((seed >> 13u) & 7u);
    bool shade = (seed & 0x20000000u) != 0u;
    float pitch = float(seed & 255u) / 64.;
    float cell = float((seed >> 16u) & 7u);
    float rise = 2. + float((seed >> 24u) & 31u) / 8.;
    vec2 size = vec2(pitch * float((seed >> 19u) & 7u), .951 * rise);
    vec2 at = vec2(p.x + pitch * (.5 + cell), aboveFloor) + slope * paneOffset;
    if (any(lessThan(at, vec2(0.))) || any(greaterThan(at, size)))
        return vec3(.005, .004, .003);
    vec2 delta = mix(-at, size - at, greaterThan(slope, vec2(0.)));
    vec2 side = abs(delta) / max(abs(slope), vec2(.001));
    float depth = 2.83 + s * 1.81;
    float t = min(min(side.x, side.y), depth);
    vec2 q = at + t * slope;
    float aa = clamp(texel * (1. + .08 * t), .002, .135);
    vec3 lamp = mix(vec3(1., .52, .19), vec3(.93, .85, .72), s * .77);
    bool ceiling = side.y <= t && slope.y > 0.;
    bool floorHit = side.y <= t && slope.y <= 0.;
    float u = side.x <= t ? t : q.x;
    float lightX = fract(u * .61 + s) - .5;
    vec3 col = vec3(.008, .008, .009);
    bool mapped = mappedRooms();
    if (mapped) {
        float grazing = side.y <= t ? abs(slope.y) : side.x <= t ? abs(slope.x) : 1.;
        vec3 point = vec3(q.x - .5 * size.x, q.y - .47 * size.y, t);
        int slot = int(4u * fit + ((seed >> 22u) & 3u));
        // Additional restaurant and boutique interiors break up long streets.
        if (fit == 1u && s > .69)
            slot = s > .842 ? 23 : 22;
        if (fit == 2u && s > .79)
            slot = s > .894 ? 17 : 16;
        col = roomSurface(point, slot, aa / max(.19, grazing), s);
    } else if (ceiling || floorHit) {
        float lit = ceiling ? stroke(lightX, .04, aa) * stroke(fract(t * .63) - .5, .06, aa) : 0.;
        col += lamp * (ceiling ? .032 : .013) + lamp * lit * .61;
    } else {
        float lit = 1. - smoothstep(.0, .51, abs(lightX));
        float close = 1. - smoothstep(.047, .105, aa);
        float halo = .5 + .5 * lit;
        if (fit == 0u) {
            vec2 rack = vec2(u * 6.3, q.y * 2.17);
            float h = hash12(floor(rack) + s);
            float bar = stroke(fract(rack.y) - .065, .047, aa * 2.);
            float obj = stroke(fract(rack.x) - .5, .22 + h * .16, aa * 5.);
            obj *= 1. - smoothstep(.44 + h * .41 - aa, .44 + h * .41 + aa, fract(rack.y));
            float bright = smoothstep(.49, 1., q.y) * (1. - smoothstep(2.1, 2.56, q.y));
            col += lamp * (.018 + .139 * bright) * (.91 - .73 * obj - .47 * bar) * halo;
            col *= 1. - .61 * stroke(lightX, .03, aa);
        } else if (fit == 1u) {
            // Timber wainscot and framed menus behind the service counter.
            float upper = smoothstep(1.14 - aa, 1.14 + aa, q.y);
            col += lamp * (.015 + .064 * upper) * halo;
            vec2 art = vec2(lightX, q.y - 1.74);
            float frame = rectangle(art, vec2(.198, .43), .012, aa);
            float paper = rectangle(art, vec2(.178, .39), .009, aa);
            float print = stroke(fract(q.y * 17.) - .5, .205, aa * 9.) * close;
            col = mix(col, vec3(.006), frame) + lamp * paper * (.121 - .076 * print) * halo;
        } else if (fit == 2u) {
            float drape = .78 + .17 * close * cos(u * 29. + sin(u * 7.));
            vec3 cloth = mix(vec3(.021, .026, .034), vec3(.092, .064, .04), s);
            col += cloth * drape * halo;
            col += lamp * (lit * lit * .092) * smoothstep(.53, 2.4, q.y);
        } else {
            float panel = stroke(lightX, .143, aa);
            float reveal = stroke(lightX, .157, aa) - panel;
            col += mix(vec3(.029, .033, .033), vec3(.012, .015, .018), panel);
            col *= 1. - .53 * reveal;
            col += lamp * .083 * stroke(abs(lightX) - .34, .012, aa);
        }
        if (side.x <= t)
            col *= .59;
        col += lamp * .21 * stroke(q.y - size.y + .22, .018, aa);
    }
    float setBack = fit == 3u ? 1.76 : .61 + .33 * s;
    if (mapped) {
        setBack = .676 + .51 * s;
        if (t > setBack)
            col =
                displayLayer(at + slope * setBack, col, item, related, entrance, pitch, size.x, aa, lamp, s);
    } else if (!door && t > setBack)
        col = displayCase(at + slope * setBack, col, lamp, fit, s, aa);
    if (t > 1.1 && (fit == 1u || (identity & 0x1000u) != 0u)) {
        vec2 pt = at + slope * 1.1;
        pt = vec2(fract(pt.x * .56) - .5, (pt.y - size.y + .67) * .56);
        float cord = stroke(pt.x, .006, aa) * step(.0, pt.y);
        float shade = rectangle(pt, vec2(.087, .061), .052, aa);
        col = mix(col, vec3(.006), cord);
        col = mix(col, lamp * .64, shade);
        col += lamp * (.137 / (1. + dot(pt, pt) * 216.));
    }
    float night = 1. - smoothstep(-.12, .12, frame.sun.y);
    float canopy = shade ? .79 : 1.;
    float shadeLevel = mix(1., .78, smoothstep(.028, .25, frame.sun.y));
    float closed = fit != 1u && s < .19 ? .46 : 0.;
    return col * (.51 + .43 * s) * canopy * shadeLevel * (1. - .41 * night) * (1. - night * closed);
}

#endif
