#ifndef FROG_ATMOSPHERE_GLSL
#define FROG_ATMOSPHERE_GLSL
#include "pages.glsl"

// Smooth lattice noise and analytic derivatives. The sky uses only the value.
float hash12(vec2 p) {
    vec3 v = fract(p.xyx * vec3(0.1031, 0.1030, 0.0973));
    v += dot(v, v.yzx + 33.33);
    return fract((v.x + v.y) * v.z);
}

vec3 lattice(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    vec2 a = vec2(hash12(i), hash12(i + vec2(1.0, 0.0)));
    vec2 b = vec2(hash12(i + vec2(0.0, 1.0)), hash12(i + vec2(1.0)));
    vec2 g = mix(a, b, f.y);
    vec2 t = fract(p);
    vec2 slope = vec2(g.y - g.x, mix(b.x - a.x, b.y - a.y, f.x)) * (6.0 * t * (1.0 - t));
    return vec3(mix(g.x, g.y, f.x) - 0.5, slope);
}

vec3 viewRay() {
    vec2 p = (gl_FragCoord.xy - frame.sampleInfo.xy) * (2.0 / frame.viewport.xy) - 1.0;
    return normalize(frame.forwardTime.xyz + p.x * frame.rightTan.w * frame.rightTan.xyz -
                     p.y * frame.upTan.w * frame.upTan.xyz);
}

// Optical distances are in km. The two density columns represent molecular air
// and the thinner aerosol layer in the valleys. RGB holds linear radiance.
const vec2 invScale = vec2(1.0 / 8.0, 1.0 / 1.45);
const vec3 rayleigh = vec3(0.0058, 0.0135, 0.0331);
const float aerosol = 0.018;

vec3 extinction(vec2 column) {
    return column.x * rayleigh + column.y * aerosol;
}

vec3 sunlightAt(float h, float mu) {
    vec2 density = exp(-max(h, 0.) * invScale);
    vec2 mass = density / (invScale * sqrt(vec2(max(mu, 0.) * max(mu, 0.)) + vec2(.0015, .00035)));
    vec3 tint = mix(vec3(1.17, .86, .80), vec3(1., .99, 1.04), smoothstep(.04, .46, mu));
    return exp(-extinction(mass)) * tint * smoothstep(-.055, .015, mu);
}
vec3 sunlight(float h) {
    return sunlightAt(h, frame.sun.y);
}
vec3 skyAt(float mu) {
    return mix(vec3(.0018, .0035, .008),
               mix(vec3(.025, .04, .085), vec3(.115, .182, .286), smoothstep(-.06, .38, mu)),
               smoothstep(-.19, -.025, mu));
}
vec3 skylight() {
    return skyAt(frame.sun.y);
}
vec3 airAt(vec3 surface, vec3 ray, vec2 column, float scatterHeight, float sunAngle) {
    vec3 optical = extinction(column);
    vec3 trans = exp(-optical);
    float mu = clamp(dot(ray, frame.sun.xyz), -1.0, 1.0);
    float molecularPhase = 0.1875 * (1.0 + mu * mu);
    const float g = 0.78;
    float aerosolPhase = 0.25 * (1.0 - g * g) / pow(1.0 + g * g - 2.0 * g * mu, 1.5);
    vec3 molecular = rayleigh * column.x / max(optical, vec3(1e-6));
    vec3 phase = mix(vec3(aerosolPhase), vec3(molecularPhase), molecular);
    vec3 radiance = 1.47 * phase * sunlightAt(scatterHeight, sunAngle) + 0.61 * skyAt(sunAngle);
    // Light scattered back into the low air above the city. Use the
    // same optical column on geometry and sky rays to keep the horizon continuous.
    if (frame.bay.w > 0. && sunAngle < .01 && frame.eye.y < 9600.) {
        vec2 center = vec2(2600., 800.) - frame.bay.xy;
        float along = clamp(dot(center, ray.xz), 0., 14500.);
        float glow = 1. - smoothstep(3500., 18000., length(center - along * ray.xz));
        glow *= exp(-max(.0, ray.y) * 4. - frame.eye.y * .00047);
        glow *= 1. - smoothstep(-.19, .01, sunAngle);
        radiance += glow * vec3(.040, .024, .024);
    }
    return surface * trans + radiance * (1.0 - trans) * (0.78 + 0.22 * trans.g);
}

// Average density along a finite ray over terrain. The two-point Gauss rule
// includes the dip below the tangent over long distances. Both endpoints are
// measured above their local ground datum.
vec3 aerialPerspective(vec3 surface, vec3 ray, float distanceKm, float groundKm) {
    float dip = distanceKm * distanceKm * (1000.0 * frame.world.y / 12.0);
    float a = max(mix(frame.eye.y * 0.001, groundKm, 0.211325) - dip, 0.0);
    float b = max(mix(frame.eye.y * 0.001, groundKm, 0.788675) - dip, 0.0);
    vec2 column = 0.5 * distanceKm * (exp(-a * invScale) + exp(-b * invScale));
    return airAt(surface, ray, column * .85, .5 * (a + b), frame.sun.y);
}

// An optically thin, wind-stretched ice layer at 10.5 km. Fade the long,
// grazing paths into the horizon and the layer itself as the eye approaches.
vec3 cirrus(vec3 ray, vec3 sky) {
    const float height = 10500.0;
    float above = height - frame.eye.y;
    if (frame.stream.w <= 0. || above <= 0.0 || ray.y <= 0.0)
        return sky;
    float radius = 1.0 / frame.world.y;
    float b = ray.y * (radius + frame.eye.y);
    float c = above * (2.0 * radius + height + frame.eye.y);
    float distanceM = c / (b + sqrt(b * b + c));
    if (distanceM >= 98000.0)
        return sky;
    vec2 p = (frame.eye.xz + ray.xz * distanceM) * 0.001;
    p -= vec2(0.019, 0.007) * frame.forwardTime.w;
    p = mat2(0.94, -0.342, 0.342, 0.94) * p;

    float spread = lattice(p / 22.0).x;
    float curl = lattice(p / 6.7).x;
    float billow = lattice(p / 1.93).x;
    p += vec2(2.0 * curl, 5.2 * spread + 2.45 * curl + 0.61 * billow);
    float body = lattice(p / vec2(9.5, 4.3)).x;
    float streaks = lattice(p / vec2(3.8, 1.14)).x;
    float wisps = lattice(p / vec2(1.48, 0.37)).x;
    float ice =
        smoothstep(-0.07, 0.64,
                   0.68 * spread + 0.31 * curl + 0.68 * body + 0.36 * streaks + 0.18 * wisps + 0.15 * billow);
    float fade = smoothstep(0.0, 2500.0, above) * (1.0 - smoothstep(39000.0, 98000.0, distanceM));
    float toward = max(dot(ray, frame.sun.xyz), 0.0);
    vec3 light = skylight() + sunlight(10.5) * (0.59 + 0.47 * toward * toward);
    return mix(sky, max(light, sky), 0.15 * ice * fade);
}

// Surface radiance from the global basemap. Alpha contains emission, independent
// of the day texture. A single sun in ECEF fixes the terminator on the globe.
float ocean(vec3 rgb, float h) {
    return (1. - smoothstep(1., 45., h)) * (1. - smoothstep(.012, .09, rgb.r + .50 * rgb.g)) *
           smoothstep(-.003, .004, rgb.b - rgb.r);
}
vec3 blueWater(vec3 rgb) {
    return vec3(.002, .016, .058) + min(rgb * vec3(.4, .68, .82), vec3(.025, .18, .26));
}
vec3 nightGlow(float value, float sun, vec2 uv, float distanceM) {
    float energy = value * value * (.22 + .78 * value);
    if (sun < .04 && frame.eye.y < 56000. && value > .005) {
        // Orbital radiance covers kilometres per texel. At flight height
        // resolve the field into scattered lights instead of lighting every
        // hillside continuously. Blend to its mean below pixel resolution.
        vec2 grid = uv * vec2(524288., 262144.);
        vec2 d = fract(grid) - .5;
        float subpixel = smoothstep(14., 84., distanceM * 2. * frame.upTan.w / frame.viewport.y);
        float level = hash12(floor(grid));
        float lamp = smoothstep(.58, .95, level) * exp(-dot(d, d) * 26.);
        float local = .009 + mix(lamp, .028, subpixel);
        energy *= mix(local, 1., smoothstep(3500., 56000., frame.eye.y));
    }
    return vec3(1., .54, .18) * energy * (1. - smoothstep(-.20, .04, sun)) * .78;
}
// The same tile pyramid spans both paths. At continental scales the planet
// is analytical, so sample colour from pages before the local mesh appears.
vec3 orbitalPhoto(vec3 normal, vec3 base, float footprint) {
    if (frame.stream.y <= 0. || frame.eye.y >= 4500000. || footprint > 5200.)
        return base;
    vec2 angle = angularDelta(normal);
    float target = pageLimit(angle, footprint);
    if (target <= 5. || poleFade(angle) == 0.)
        return base;
    vec2 mt = mercatorOffset(angle);
    vec3 color = vec3(0.);
    float parent = 1.;
    for (int z = min(13, int(ceil(target))); z >= 6 && parent > .0001; --z) {
        PageSample page;
        if (!lookup(mt, z, target, page))
            continue;
        float a = page.weight * poleFade(angle);
        vec3 tile = textureLod(pagePhoto, page.uv, 0.).rgb;
        color += tile * (parent * a);
        parent *= 1. - a;
    }
    return color + parent * base;
}
vec3 worldSurface(vec3 normal, vec3 ray, float distanceM, bool usePages) {
    vec2 uv = globalUV(normal);
    float facing = max(.065, -dot(ray, normal));
    float stepM = distanceM * 2. * frame.upTan.w / frame.viewport.y;
    float mip = max(0., log2(max(.0001, stepM / (4886. * sqrt(facing)))) - .4);
    vec4 photo = textureLod(earthPhoto, uv, mip);
    if (usePages)
        photo.rgb = orbitalPhoto(normal, photo.rgb, stepM * .74 / sqrt(facing));
    float h = textureLod(earthDEM, uv, max(0., mip - 1.)).r * 65535.;
    float water = ocean(photo.rgb, h);
    float noon = dot(normal, frame.sun.xyz);
    float direct = noon;
    if (water < 1. && mip < 3.) {
        vec2 du = vec2(1. / 4096., 0.);
        vec2 dv = vec2(0., 1. / 2048.);
        float e = textureLod(earthDEM, uv + du, 0.).r;
        float w = textureLod(earthDEM, uv - du, 0.).r;
        float s = textureLod(earthDEM, uv + dv, 0.).r;
        float n = textureLod(earthDEM, uv - dv, 0.).r;
        vec3 polar = vec3(0., frame.globe.y, -frame.globe.x);
        vec3 east = cross(polar, normal);
        float parallel = max(.02, length(east));
        east /= parallel;
        vec3 south = cross(east, normal);
        vec3 slope = normalize(normal - 5.3 * ((e - w) / parallel * east + (s - n) * south));
        direct = mix(dot(slope, frame.sun.xyz), noon, smoothstep(1.2, 3., mip));
    }
    vec3 land = photo.rgb * .76 + .21 * sqrt(photo.rgb);
    vec3 base = mix(land, blueWater(photo.rgb), water);
    if (frame.world.w == 2.)
        base = mix(mix(vec3(.14, .17, .092), vec3(.72), smoothstep(900., 4100., h)), vec3(.009, .045, .092),
                   water);
    vec3 daylight = sunlightAt(.001 * h, noon);
    vec3 ambient = skyAt(noon) * vec3(1.5, 1.29, 1.12);
    vec3 ground = base * (ambient + daylight * max(0., direct) * 1.07);
    if (water > 0.) {
        float reflection = max(dot(reflect(ray, normal), frame.sun.xyz), 0.);
        float ripple = .13 * pow(reflection, 26.) + .54 * pow(reflection, 186.);
        ground += water * (daylight * ripple * (.26 + .74 * pow(1. - facing, 2.)) +
                           ambient * .17 * pow(1. - facing, 3.));
    }
    return ground + nightGlow(photo.a, noon, uv, distanceM);
}

vec3 cloudDeck(vec3 surface, vec3 ray, vec3 normal, float distanceM) {
    float enabled = frame.stream.w * smoothstep(10500., 44000., frame.eye.y);
    if (enabled <= 0.)
        return surface;
    float facing = max(.08, -dot(ray, normal));
    vec3 at = normalize(normal - ray * (8800. * frame.world.y / facing));
    float solar = dot(frame.sun.xyz, at);
    vec2 uv = globalUV(at);
    float mip = max(0., log2(max(.01, distanceM * 2. * frame.upTan.w / (frame.viewport.y * 9772. * facing))));
    float raw = textureLod(earthClouds, uv, mip).r;
    float cover = smoothstep(.065, .93, raw);
    float shadow =
        textureLod(earthClouds, globalUV(normal + frame.sun.xyz * .002 / max(.24, solar)), mip + .1).r;
    vec3 source = surface * (1. - .45 * enabled * smoothstep(.16, .85, shadow));
    vec3 white = vec3(.84, .89, .96);
    vec3 clouds = white * (skyAt(solar) + sunlightAt(8.8, solar) * max(0., solar) * (.87 + raw * .27));
    return mix(source, clouds, enabled * cover);
}

vec3 space(vec3 ray) {
    float angle = length(ray - frame.sun.xyz);
    float pixel = min(.004, 1.5 * frame.upTan.w / frame.viewport.y);
    float disk = 1. - smoothstep(.00465 - pixel, .00465 + pixel, angle);
    float bloom = .52 * exp(-angle * 70.) + 3.8 * exp(-angle * 185.);
    vec3 source = vec3(1., .91, .74) * (disk * 18. + bloom);
    float dark = max(1. - smoothstep(-.18, .0, frame.sun.y), smoothstep(45e3, 125e3, frame.eye.y));
    if (dark > 0.) {
        // Sparse stars tied to the world direction. Bound apparent size against
        // the output pixel angle and suppress them in daylight.
        vec2 p = globalUV(ray) * vec2(5900., 2950.);
        vec2 id = floor(p);
        float seed = hash12(id);
        vec2 center = .18 + .64 * vec2(hash12(id + 31.), hash12(id - 37.));
        vec2 delta = fract(p) - center;
        float st = exp(-dot(delta, delta) * 25.);
        float energy = pow(seed, 320.) * st;
        source += dark * (vec3(.00015, .00028, .00065) + energy * vec3(.38, .45, .56));
    }
    return source;
}

// Integrate through the visible portion of the atmosphere. This works both
// inside and outside the shell. No atmosphere is added to rays missing it.
vec3 background(vec3 ray) {
    const float top = 96.;
    float r = .001 / frame.world.y;
    float height = max(frame.eye.y * .001, .001);
    float b = (r + height) * ray.y;
    float c = height * (2. * r + height);
    float earthDisc = b * b - c;
    bool land = b < 0. && earthDisc >= 0.;
    float atmoDisc = b * b + (top - height) * (2. * r + top + height);
    if (atmoDisc <= 0. || (height >= top && b >= 0.))
        return space(ray);
    float start = max(0., -b - sqrt(atmoDisc));
    float end = land ? c / (sqrt(max(earthDisc, 0.)) - b) : max(0., sqrt(atmoDisc) - b);
    float closest = clamp(-b, start, end);
    vec2 column = vec2(0.);
    const int steps = 9;
    float side = (start + end - 2. * closest) / max(end - start, .001);
    for (int i = 0; i < steps; ++i) {
        float u = (float(i) + .5) / float(steps);
        float t = mix(start, end, u + side * (u * u - u));
        float dt = (1. + side * (2. * u - 1.)) * (end - start) / float(steps);
        float rr = c + t * (t + 2. * b);
        float alt = rr / (r + sqrt(max(r * r + rr, 0.)));
        column += dt * exp(-max(alt, 0.) * invScale);
    }
    vec3 origin = vec3(0., r + height, 0.);
    vec3 normal = normalize(origin + ray * closest);
    float sunAngle = dot(normal, frame.sun.xyz);
    vec3 source;
    if (land) {
        source = worldSurface(normal, ray, end * 1000., true);
        source = cloudDeck(source, ray, normal, end * 1000.);
    } else {
        source = space(ray);
    }
    float scatterHeight = mix(min(height, 4.) + 2., 1.45, smoothstep(.25, 1., 1. - ray.y));
    vec3 integrated = airAt(source, ray, column, scatterHeight, sunAngle);
    return cirrus(ray, integrated);
}
vec4 displayColor(vec3 linear) {
    // Photograph-like shoulder, followed by sub-code-value dithering of the
    // sky. The swapchain handles the linear-to-sRGB conversion.
    vec3 x = max(linear, vec3(0.0)) * (1.68 * frame.sun.w);
    vec3 mapped = x * (2.51 * x + 0.03) / (x * (2.43 * x + 0.59) + 0.14);
    float dither = fract(52.982 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5;
    return vec4(clamp(mapped + (dither / 255.0) * (1.96 * sqrt(mapped) + 0.045), 0.0, 1.0), 1.0);
}

#endif
