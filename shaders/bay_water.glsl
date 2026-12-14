#ifndef FROG_BAY_WATER
#define FROG_BAY_WATER
layout(set = 0, binding = 29) uniform texture2D waterMirror;
vec3 bayOcean(vec2 p, vec3 ray, float dist, float pixels, float shade) {
    // Wind streaks on the bay, two crossing wave trains and a rough sun path.
    float time = frame.forwardTime.w;
    mat2 wind = mat2(.89, .456, -.456, .89);
    vec2 g = wind * p;
    vec2 h = lattice(g * vec2(.009, .048) + vec2(time * .07, 0.)).yz * .019;
    h += lattice(g * vec2(.051, .16) + vec2(time * .13, -time * .27)).yz * .034 *
         (1. - smoothstep(3., 16., pixels));
    h += lattice(p * vec2(.39, .22) + vec2(-time * .5, time * .17)).yz * .040 *
         (1. - smoothstep(.9, 7.5, pixels));
    h += lattice(g * vec2(.67, 1.44) + vec2(-time * .37, time * .63)).yz * .055 *
         (1. - smoothstep(.48, 3.2, pixels));
    h = transpose(wind) * h;
    vec3 n = normalize(vec3(h.x, 1., h.y));
    vec3 r = reflect(ray, n);
    float fresnel = .048 + .79 * pow(1. - clamp(-dot(ray, n), 0., 1.), 4.);
    float spec = pow(max(0., dot(r, frame.sun.xyz)), 208.);
    float grazing = exp(-max(0., r.y) * 4.);
    float daylight = smoothstep(-.145, .25, frame.sun.y);
    vec3 sky = skylight() * vec3(.85, .90, .91) + vec3(.17, .145, .115) * grazing * (.04 + .96 * daylight);
    float occluder = 0.;
    if (frame.site.w == 1. && frame.eye.y < 2600.) {
        vec2 bump = vec2(dot(h, frame.rightTan.xz), dot(h, frame.forwardTime.xz));
        vec2 longWave = lattice(g * vec2(.016, .075) + vec2(time * .052, .10 * time)).yz;
        vec2 uv =
            gl_FragCoord.xy / frame.viewport.xy + bump * vec2(.110, .232) + longWave * vec2(.0006, .0032);
        vec4 hit = textureLod(sampler2D(waterMirror, bayLinear), uv, 0.);
        float edge = max(abs(uv.x - .5), abs(uv.y - .5));
        float strength = (1. - smoothstep(.484, .50, edge)) * (1. - smoothstep(820., 2600., frame.eye.y));
        occluder = hit.a * strength;
        // Transparent pixels are black, so filtering gives premultiplied RGB.
        sky = sky * (1. - occluder) + hit.rgb * strength * .90;
    }
    float tide = lattice(g * .00072).x + .18 * lattice(g * .008).x;
    vec3 base = mix(vec3(.007, .024, .044), vec3(.014, .061, .072), .55 + tide);
    vec3 sea = mix(base * (.04 + .96 * daylight), sky, fresnel) * (.55 + .45 * shade);
    return sea + sunlight(0.) * shade * spec * (.45 + 1.55 * fresnel) * (1. - occluder);
}

// Follow the hull in wake coordinates, with short-lived water-anchored
// bubbles and widening, curved bow-wave flanks on either side.
float foamCoverage(vec2 uv, vec2 p) {
    float t = frame.forwardTime.w;
    float u = abs(uv.x), v = uv.y;
    float body = lattice(p * .42 + vec2(.72 * t, .3 * t)).x;
    float bubbles = lattice(p * 1.7 - vec2(.41 * t, .6 * t)).x;
    float crest = abs(u - .80 + .12 * sqrt(v) + .108 * body);
    float arms = 1. - smoothstep(.00, .13 + .14 * v, crest);
    float keel = 1. - smoothstep(.04, .7 - .45 * v, u);
    float foam = max(arms * .78, keel * (.84 - .55 * v));
    foam += .54 * body + .34 * bubbles;
    return clamp(foam, 0., .96) * (1. - smoothstep(.34, 1., v)) * (1. - smoothstep(.78, 1., u));
}
#endif
