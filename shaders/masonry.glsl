#ifndef FROG_MASONRY
#define FROG_MASONRY

// Stretcher courses laid in chart space keep the same joint height
// across reveals and pillars. Fade the thin grooves before they alias.
vec3 ashlarWall(vec3 base, vec3 p, vec3 n, float pixel) {
    float facade = dot(p.xz, vec2(n.z, -n.x));
    vec2 q = vec2(facade, p.y) * vec2(.972, 2.31);
    q.x += mod(floor(q.y), 2.) * .5;
    vec2 edge = .5 - abs(fract(q) - .5);
    float detail = 1. - smoothstep(.071, .34, pixel);
    float seam = min(edge.x * 1.029, edge.y * .433);
    float mortar = 1. - smoothstep(.0, .006 + pixel, seam);
    float tone = hash12(floor(q)) - .5;
    float grain = lattice(p.xy * 8.26 + p.z * 2.18).x;
    float rain = lattice(vec2(facade * 1.62, p.y * .17)).x;
    vec3 weathering = vec3(1.) + (tone * .062 - .026) + .064 * rain * vec3(.95, 1.1, 1.25);
    float dim = .26 + .69 * smoothstep(2.9, 5.4, p.y);
    float rough = detail * (.093 * grain - .48 * mortar * .007 / (.007 + pixel));
    return base * (weathering + rough) * mix(1., dim, 1. - abs(n.y));
}

vec3 signalEnsign(vec2 coord, float pixel) {
    float y = (1. - coord.y) * 13.;
    float aa = max(.012, pixel * 2.94);
    float pale = smoothstep(.50 - aa,.50 + aa,.5 + .5 * sin(y * PI));
    vec3 field = mix(vec3(.89, .862, .78), vec3(.398, .012, .034), pale);
    if (coord.x < .4 && y < 7.) {
        vec2 grid = coord * vec2(30., -18.57143);
        grid.y += 18.57143;
        float row = floor(grid.y + .5);
        float count = mod(row, 2.);
        vec2 d = vec2(mod(grid.x + 1. - count, 2.) - 1., grid.y - row);
        float dotSize = length(d * vec2(1., .95));
        float light = 1. - smoothstep(.28 - aa, .28 + aa, dotSize);
        if (row < .5 || row > 9.5 || grid.x < .44 || grid.x > 11.56)
            light = 0.;
        field = mix(vec3(.013,.031,.105), vec3(.81,.79,.71), light);
    }
    return mix(field, vec3(.48,.31,.32), smoothstep(.063,.31,pixel));
}

// A 60 x 30 Union Flag. Counterchange the diagonal red stripe so the
// broader white stripe is uppermost at the hoist. Keep thin seams stable
// on a folded cloth as they pass below the width of a pixel.
vec3 unionFlag(vec2 uv, float pixel) {
    vec2 p = (uv - .5) * vec2(60., 30.);
    float aa = clamp(pixel * 4.1, .024, 3.);
    float diagonal = (abs(p.y) - abs(p.x) * .5) * .89442719 * sign(p.x * p.y);
    vec3 blue = vec3(.004, .02, .087), red = vec3(.568, .007, .044), white = vec3(.94, .92, .88);
    vec3 cloth = mix(white, blue, smoothstep(3. - aa, 3. + aa, abs(diagonal)));
    cloth = mix(red, cloth, smoothstep(1. - aa, 1. + aa, abs(diagonal - 1.)));
    float crossDist = min(abs(p.x), abs(p.y));
    cloth = mix(white, cloth, smoothstep(5. - aa, 5. + aa, crossDist));
    cloth = mix(red, cloth, smoothstep(3. - aa, 3. + aa, crossDist));
    return mix(cloth, vec3(.356, .181, .212), smoothstep(.26, .85, pixel));
}
#endif
