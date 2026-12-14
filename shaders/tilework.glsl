#ifndef FROG_TILEWORK
#define FROG_TILEWORK

// Red bricks are two units long. Across each four-cell diagonal the
// first pair lies along X and the second along Y, interlocking the runs.
vec3 herringbone(vec3 pigment, vec2 metres, float pixel) {
    vec2 q = mat2(.864, -.504, .504, .864) * metres / .106;
    float stain = lattice(q * .043).x;
    pigment *= .98 + .17 * stain;
    if (pixel > .24) return pigment;
    if (hasScans()) {
        SurfaceScan scan = detailScan(graniteScan, metres / 2.7, pixel / 2.7);
        pigment *= .57 + .43 * scan.color;
    }
    vec2 cell = floor(q);
    float run = mod(cell.x + cell.y, 4.);
    vec2 axis = run < 2. ? vec2(1., 0.) : vec2(0., 1.);
    vec2 start = cell - mod(run, 2.) * axis;
    vec2 delta = q - start;
    vec2 bounds = min(delta, 1. + axis - delta);
    float seam = min(bounds.x, bounds.y) * .106;
    float brick = hash12(start) - .5;
    float groove = (1. - smoothstep(.0, pixel + .004, seam)) * .004 / (.004 + pixel);
    float detail = 1. - smoothstep(.055, .24, pixel);
    float fine = lattice(q * 2.9).x * (1. - smoothstep(.01, .065, pixel));
    return pigment * (1. + detail * (.19 * brick + .23 * fine - .48 * groove));
}

// A layered rosette, diamond band and coloured spandrels in each
// glazed coffer. Coordinates on these panels are local metres.
vec3 encausticTile(vec3 base, vec2 uv, float pixel, bool ceiling) {
    if (pixel >= .145) return base;
    vec2 size = ceiling ? vec2(2.64, 4.23) : vec2(2.95, 2.36);
    vec2 p = uv - size * .5;
    vec2 cell = uv * (ceiling ? vec2(12., 20.) : vec2(9., 7.)) / size;
    float aa = clamp(pixel, .001, .12);
    vec3 umber = vec3(.192, .081, .039);
    vec3 cobalt = vec3(.056, .113, .114);
    vec3 gold = vec3(.571, .308, .127);
    vec2 edge = size * .5 - abs(p);
    float rim = min(edge.x, edge.y);
    float border = 1. - smoothstep(.091 - aa, .091 + aa, rim);
    vec2 rhombus = abs(fract(cell) - .5);
    float d = rhombus.x + rhombus.y;
    float checker = (1. - smoothstep(.31 - aa * 4., .31 + aa * 4., d));
    vec3 color = mix(base, gold, .11 * checker);
    float wear = lattice(uv * 1.68).x;
    if (hasScans()) color *= .713 + .287 * detailScan(concreteScan, uv / 1.9, pixel / 1.9).color;
    if (ceiling) {
        vec2 flower = abs(p);
        if (flower.y > 1.18) flower -= vec2(.96, 1.69);
        float r = length(flower);
        float a = atan(flower.y, flower.x + .0001);
        float arc = .241 + .099 * cos(a * 8.);
        float lace = .382 + .042 * cos(12. * a);
        float small = 1. - smoothstep(.0, .013 + aa, abs(r - lace));
        color = mix(color, umber, .7 * small);
        float ring = 1. - smoothstep(.015, .035 + aa, abs(r - arc));
        float petal = 1. - smoothstep(-aa, aa, r - arc);
        color = mix(color, mix(umber, gold, .5 + .5 * cos(73. * r)), petal);
        color = mix(color, cobalt, max(ring, 1. - smoothstep(.091, .113 + aa, r)));
        color = mix(color, gold, 1. - smoothstep(.041, .051 + aa, r));
    } else {
        color = mix(color, cobalt, checker * .41);
        color = mix(color, gold, 1. - smoothstep(.018, .027 + aa, abs(d - .5)));
    }
    color = mix(color, mix(umber, gold, checker), border);
    color *= .83 + .19 * wear;
    color *= mix(.71, 1., smoothstep(.013, .203, rim));
    vec2 edgeCell = .5 - abs(fract(cell) - .5);
    float grout = 1. - smoothstep(0., .013 + aa * 4., min(edgeCell.x, edgeCell.y));
    color *= 1. + .09 * (hash12(floor(cell)) - .5) - .53 * grout * .006 / (.006 + aa);
    return mix(color, base, smoothstep(.047, .145, pixel));
}


// Mouldings have to share the same streaks and mineral grain across
// changes of face. Sample in landmark metres to keep the scan stationary.
vec3 carvedStone(vec3 base, vec3 p, inout vec3 n, float pixel) {
    vec2 wall = vec2(abs(n.x) > abs(n.z) ? p.z : -p.x, -p.y);
    vec2 q = abs(n.y) > .6 ? p.xz : wall;
    float rain = lattice(vec2(wall.x * 1.35, p.y * .35) + 1.8).x;
    float weathering = lattice(p.xz * .43 + p.y * .236).x;
    float damp = smoothstep(.024, .491, weathering + rain * .42);
    base *= vec3(.995, .983, .973) + .18 * rain - damp * vec3(.367, .336, .26);
    if (pixel < .38 && hasScans()) {
        SurfaceScan grain = detailScan(concreteScan, q / 2.992, pixel / 2.992);
        SurfaceScan grit = detailScan(graniteScan, q / 1.38, pixel / 1.38);
        float detail = 1. - smoothstep(.041, .38, pixel);
        base *= mix(vec3(1.), grain.color * (.566 + .434 * grit.color), detail * .81);
        vec3 u = abs(n.y) > .6 ? vec3(1., 0., 0.) : normalize(vec3(n.z, 0., -n.x));
        vec2 slope = (.62 * grain.slope + .26 * grit.slope) * detail;
        n = normalize(n + u * slope.x + cross(n, u) * slope.y);
    }
    return base;
}

// Estimate the sky visible in a polished floor tile by intersecting the
// reflected ray with the arched opening at either end of the arcade.
float arcadeLight(vec3 p, vec3 r, float pixel) {
    const mat2 local = mat2(.96547, -.26050, .26050, .96547);
    vec2 floorPoint = local * p.xz - vec2(0., 2.505);
    vec2 d = local * r.xz;
    float dist = (15.425 - sign(d.y) * floorPoint.y) / max(.001, abs(d.y));
    float hit = floorPoint.x + d.x * dist;
    float offset = abs(mod(hit + 3.08, 6.16) - 3.08);
    float y = r.y * dist;
    float edge = max(abs(hit) - 8.6, length(vec2(offset, max(0., y - 2.42))) - 2.46);
    float blur = min(1.6, .07 + .024 * dist + pixel);
    return 1. - smoothstep(-blur, blur, edge);
}

// A sheltered circular pool is too high to share the lake's reflection
// plane. Intersect the wind-perturbed reflection with its concentric cast
// basins, column and coping. All lengths are local to the bronze pedestal.
vec3 reflectedTiers(vec3 water, vec3 p, vec3 r, float pixel, vec3 sky, vec3 sun) {
    float path = max(.001, length(r.xz));
    vec2 dir = r.xz / path;
    float along = -dot(p.xz, dir);
    float across = abs(dot(p.xz, vec2(dir.y, -dir.x)));
    float slope = max(.0, r.y / path);
    float fresnel = .0204 + .9796 * pow(1. - clamp(r.y, 0., 1.), 5.);
    float range = along + sqrt(max(0., 201.6 - across * across));
    float shade = 1. - smoothstep(.32, .52, slope * range);
    vec3 rim = vec3(.066, .056, .047) * (sky + sun * .12);
    vec3 color = mix(water, rim, fresnel * shade);
    if (along < .0 || across > 3.6) return color;
    float y = along * slope;
    float aa = .036 + .021 * along + min(.25, pixel);
    float width = 2.39;
    if (y > 1.37) width = 1.53;
    if (y > 2.341 - slope * 2.) width = 2.716;
    if (y > 3.148 + slope * 2.68) width = .53;
    if (y > 5.109 - slope * 1.24) width = 1.312;
    if (y > 5.65 + slope * 1.28) width = .326;
    float visible = 1. - smoothstep(width - aa, width + aa, across);
    visible *= 1. - smoothstep(7.56, 7.94, y);
    return mix(color, vec3(.023, .024, .022) * (sky + sun * .13), visible * fresnel);
}
#endif
