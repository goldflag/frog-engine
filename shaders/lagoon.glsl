#ifndef FROG_LAGOON
#define FROG_LAGOON

// Sheltered pools have no ocean swell. Transport the longer wind ripples
// faster than the short ones and filter their slopes before specular shading.
vec3 lagoonSurface(vec3 point, vec3 ray, float pixel, vec3 bottom,
                   vec3 sun, vec3 sky, float lit, out vec3 reflected) {
    float speed = length(frame.wind.xy);
    vec2 along = speed > .01 ? frame.wind.xy / speed : vec2(1., 0.);
    vec2 across = vec2(-along.y, along.x);
    vec2 p = vec2(dot(point.xz, along), dot(point.xz, across));
    float t = frame.wind.w;
    float breeze = smoothstep(.5, 16., speed);
    float rain = weatherRain();
    float fine = 1. - smoothstep(.02, .15, pixel);

    vec2 slope = vec2(0.);
    if (pixel < .51) {
        vec3 longWave = lattice(vec2(3.24, 1.16) * (p - vec2(.79, .069) * t));
        slope = vec2(.034, .014) * longWave.yz * (1. - smoothstep(.11, .51, pixel));
        if (fine > .0) {
            vec3 shortWave = lattice(vec2(12.8, 5.95) * (p - vec2(.394, -.119) * t));
            slope += fine * vec2(.035, .019) * shortWave.yz;
        }
        slope *= .18 + 1.62 * breeze;
        if (rain > .0 && fine > .0) {
            // A drop expands and decays before reaching the edge of its cell.
            vec2 tile = point.xz * 3.4;
            vec2 cell = floor(tile);
            float phase = fract(t * 2.28 + hash12(cell));
            vec2 center = vec2(hash12(cell + 7.), hash12(cell - 31.)) * .33 + .335;
            vec2 d = fract(tile) - center;
            float radius = length(d);
            float ring = (radius - phase * .336) * 42.;
            float impact = cos(ring) * exp(-.22 * ring * ring) * (1. - phase);
            slope += d / max(.001, radius) * (.173 * rain * fine * impact);
        }
    }

    vec2 tilt = along * slope.x + across * slope.y;
    vec3 n = normalize(vec3(-tilt.x, 1., -tilt.y));
    vec3 r = reflect(ray, n);
    reflected = r;
    float incidence = clamp(dot(n, -ray), .0, 1.);
    float fresnel = .02037 + .97963 * pow(1. - incidence, 5.);
    float rough = .024 + .048 * breeze + .033 * rain + .028 * (1. - fine);
    vec3 vault = skyReflection(r, rough, 2.).rgb;
    vec4 cloud = skyReflection(r, rough, 1.) * weatherVisibility();
    vault = vault * (1. - cloud.a) + cloud.rgb;

    // In San Francisco the bluff and high path interrupt the reflected sky
    // even behind the camera. Other charts have no local Bay elevation.
    float slopeToBank = .0;
    if (frame.site.w == 1. && r.y < .64) {
        for (int i = 0; i < 5; ++i) {
            float distanceM = 8. * exp2(float(i));
            float h = bayHeight(point.xz + r.xz * distanceM, float(i) * .36);
            slopeToBank = max(slopeToBank, (h - point.y) / distanceM);
        }
    }
    float rim = smoothstep(-rough, rough, r.y - slopeToBank);
    vec3 light = sky + sun * (lit * max(.0, beamDirection().y));
    vec3 bank = vec3(.058, .052, .035) * light;
    float mottling = lattice(point.xz * .238 + slope).x;
    vec3 body = bottom * light * (.41 + .21 * mottling);
    vec3 color = mix(body, mix(bank, vault, rim), fresnel);

    // Broaden the reflected sun when individual facets become subpixel.
    float spread = rough * rough;
    float specular = exp(-max(.0, 1. - dot(r, beamDirection())) / spread);
    color += sun * (lit * rim * fresnel * specular / (6.283185 * spread));
    return color;
}

// Concrete exposed to salt spray. The large stains and gravity streaks
// stay registered through changes of face and across the joints in a wall.
// The material scan adds fine aggregate and its relief at walking distance.
vec3 weatheredMasonry(vec3 albedo, vec3 p, inout vec3 n, float pixel) {
    vec2 wall = vec2(abs(n.x) > abs(n.z) ? p.z : -p.x, -p.y);
    vec2 uv = abs(n.y) > .6 ? p.xz : wall;
    vec2 offset = vec2(.71, -.83) * p.y;
    float stain = lattice(.66 * p.xz + offset * .33).x;
    float surface = lattice(uv * 2.36 + stain).x;
    float strand = lattice(p.xz * 4.31 + offset * .21).x;
    float close = 1. - smoothstep(.11, .7, pixel);
    float dark = smoothstep(.11, .43, stain + (.63 * surface + .53 * strand) * close);
    vec3 base = albedo * (vec3(.94) + .25 * stain + (.21 * surface + .173 * strand) * close);
    base *= mix(vec3(1.), vec3(.39, .42, .32), dark);
    if (close > .0 && hasScans()) {
        SurfaceScan coarse = detailScan(concreteScan, uv / 3.14, pixel / 3.14);
        SurfaceScan fine = detailScan(graniteScan, uv / 1.20, pixel / 1.20);
        base *= mix(vec3(1.), coarse.color * (.56 + .44 * fine.color), close);
        vec3 u = abs(n.y) > .6 ? vec3(1., 0., 0.) : normalize(vec3(n.z, 0., -n.x));
        vec3 v = cross(n, u);
        vec2 slope = (.74 * coarse.slope + .44 * fine.slope) * close;
        n = normalize(n + u * slope.x + v * slope.y);
    }
    return base;
}

#endif
