#ifndef FROG_ATMOSPHERE_GLSL
#define FROG_ATMOSPHERE_GLSL

layout(set = 0, binding = 0, std140) uniform Frame {
    mat4 viewProj;
    vec4 eye;
    vec4 rightTan;
    vec4 upTan;
    vec4 forwardTime;
    vec4 sun;
    vec4 viewport;
    vec4 world;
} frame;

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
    vec2 p = gl_FragCoord.xy * (2.0 / frame.viewport.xy) - 1.0;
    return normalize(frame.forwardTime.xyz + p.x * frame.rightTan.w * frame.rightTan.xyz
                                         - p.y * frame.upTan.w * frame.upTan.xyz);
}

// Optical distances are in km. The two density columns represent molecular air
// and the thinner aerosol layer in the valleys. RGB holds linear radiance.
const vec2 invScale = vec2(1.0 / 8.0, 1.0 / 1.45);
const vec3 rayleigh = vec3(0.0058, 0.0135, 0.0331);
const float aerosol = 0.018;

vec3 extinction(vec2 column) {
    return column.x * rayleigh + column.y * aerosol;
}

vec3 sunlight(float h) {
    // Approximate slant path through the curved atmosphere, finite at sunset.
    vec2 density = exp(-max(h, 0.0) * invScale);
    float mu = max(frame.sun.y, 0.0);
    vec2 mass = density / (invScale * sqrt(vec2(mu * mu) + vec2(0.0015, 0.00035)));
    vec3 tint = mix(vec3(1.17, 0.86, 0.80), vec3(1.0, 0.99, 1.04), smoothstep(0.04, 0.46, mu));
    return exp(-extinction(mass)) * tint * smoothstep(-0.055, 0.015, frame.sun.y);
}

vec3 skylight() {
    // Broadband multiple scattering and light from the sky dome.
    return mix(vec3(0.025, 0.04, 0.085), vec3(0.115, 0.182, 0.286),
               smoothstep(-0.06, 0.38, frame.sun.y));
}

vec3 air(vec3 surface, vec3 ray, vec2 column, float scatterHeight) {
    vec3 optical = extinction(column);
    vec3 trans = exp(-optical);
    float mu = clamp(dot(ray, frame.sun.xyz), -1.0, 1.0);
    float molecularPhase = 0.1875 * (1.0 + mu * mu);
    const float g = 0.78;
    float aerosolPhase = 0.25 * (1.0 - g * g) / pow(1.0 + g * g - 2.0 * g * mu, 1.5);
    vec3 molecular = rayleigh * column.x / max(optical, vec3(1e-6));
    vec3 phase = mix(vec3(aerosolPhase), vec3(molecularPhase), molecular);
    vec3 radiance = 1.47 * phase * sunlight(scatterHeight) + 0.61 * skylight();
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
    return air(surface, ray, column * 0.85, 0.5 * (a + b));
}

// Integrate to the limb of a spherical atmosphere or the distant Earth. Also
// used beyond the regional dataset, so drawing stops without a cut at the horizon.
vec3 background(vec3 ray) {
    float radius = 0.001 / frame.world.y;
    float h = max(frame.eye.y * 0.001, 0.001);
    const float top = 96.0;
    float b = (radius + h) * ray.y;
    float c = h * (2.0 * radius + h);
    float groundDisc = b * b - c;
    bool hitsEarth = b < 0.0 && groundDisc >= 0.0;
    float topDisc = b * b + (top - h) * (2.0 * radius + top + h);
    float start = max(0.0, -b - sqrt(max(0.0, topDisc)));
    float end = hitsEarth ? c / (sqrt(max(groundDisc, 0.0)) - b)
                          : max(0.0, sqrt(max(topDisc, 0.0)) - b);
    // More samples near the denser end of the ray. Use the altitude of the
    // closest point to avoid a loss of precision at grazing angles.
    float closest = clamp(-b, start, end);
    vec2 column = vec2(0.0);
    const int steps = 7;
    for (int i = 0; i < steps; ++i) {
        float u = (float(i) + 0.5) / float(steps);
        float side = (start + end - 2.0 * closest) / max(end - start, 0.001);
        float t = mix(start, end, u + side * (u * u - u));
        float dt = (1.0 + side * (2.0 * u - 1.0)) * (end - start) / float(steps);
        float radial2 = c + t * (t + 2.0 * b);
        float altitude = radial2 / (radius + sqrt(max(radius * radius + radial2, 0.0)));
        column += dt * exp(-max(altitude, 0.0) * invScale);
    }
    vec3 surface;
    if (hitsEarth) {
        // Desaturated, distant land in the direction of the planet.
        surface = vec3(0.078, 0.102, 0.086)
                * (skylight() + sunlight(0.65) * max(frame.sun.y, 0.0));
    } else {
        float angle = length(ray - frame.sun.xyz);
        float pixel = min(0.004, 1.5 * frame.upTan.w / frame.viewport.y);
        float disk = 1.0 - smoothstep(0.00465 - pixel, 0.00465 + pixel, angle);
        float bloom = 0.52 * exp(-angle * 70.0) + 3.8 * exp(-angle * 185.0);
        surface = vec3(1.0, 0.91, 0.74) * (disk * 18.0 + bloom);
    }
    float scatterHeight = mix(min(h, 4.0) + 2.0, 1.45, smoothstep(0.25, 1.0, 1.0 - ray.y));
    return air(surface, ray, column, scatterHeight);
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
