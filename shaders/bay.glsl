#ifndef FROG_BAY
#define FROG_BAY
#include "light.glsl"
layout(set = 0, binding = 27) uniform sampler bayAniso;
layout(set = 0, binding = 14) uniform texture2D bayPhoto;
layout(set = 0, binding = 15) uniform texture2D downTown;
layout(set = 0, binding = 16) uniform texture2D groundMask;
layout(set = 0, binding = 17) uniform texture2D streets;
layout(set = 0, binding = 31) uniform texture2D nearPhoto;
layout(set = 0, binding = 32, std140) uniform DetailIndex {
    uvec4 entries[64];
}
details;

#include "bay_water.glsl"

// The native 60 cm survey covers far more water than land. Each resident
// patch spans 864 m, with 32 extra texels for filtering on each side.
vec3 localImage(vec3 base, vec2 p, vec2 dx, vec2 dy, float pixels) {
    vec2 address = p / 864. + 8.;
    if (pixels > 10. || min(address.x, address.y) < 0. || max(address.x, address.y) >= 16.)
        return base;
    ivec2 cell = ivec2(address);
    uint key = details.entries[cell.y * 4 + cell.x / 4][cell.x % 4];
    uint tile = key & 255u;
    if (tile == 0u || tile > 64u)
        return base;
    vec2 uv = fract(address);
    vec4 distanceToEdge = vec4(uv.x, 1. - uv.x, uv.y, 1. - uv.y);
    vec4 masked = mix(vec4(1.), distanceToEdge, notEqual(uvec4(key) & uvec4(256, 512, 1024, 2048), uvec4(0)));
    float edge = min(min(masked.x, masked.y), min(masked.z, masked.w));
    float weight = smoothstep(.0, .092, edge) * (1. - smoothstep(3.3, 10., pixels));
    vec2 page = vec2((tile - 1u) % 8u, (tile - 1u) / 8u);
    vec2 st = (page * 1024. + 32. + uv * 960.) / 8192.;
    vec3 sharp = textureGrad(sampler2D(nearPhoto, bayAniso), st, dx / (.9 * 8192.), dy / (.9 * 8192.)).rgb;
    return mix(base, sharp, weight);
}

float hillLight(vec2 p, float h, float scale) {
    if (frame.sun.y > .84 || frame.sun.y <= .0 || scale > 80.)
        return 1.;
    float occ = 0.;
    for (int i = 0; i < 6; i++) {
        float t = 18. * exp2(float(i) * 1.34);
        float elevation = bayHeight(p + t * frame.sun.xz, max(0., float(i) - .75));
        occ = max(occ, (elevation - h - 1.) / t - frame.sun.y);
    }
    return 1. - .83 * smoothstep(.0, .048, occ);
}

vec3 bayRadiance(vec2 p, float h, vec3 ray, float dist, float footprint, vec2 dx, vec2 dy) {
    vec2 uv = p / baySpan + .5;
    float lod = max(0., log2(max(.1, footprint) / 6.));
    float spacing = 6. * exp2(lod);
    vec4 mask = textureLod(sampler2D(groundMask, bayLinear), uv, lod);
    float water = smoothstep(.27, .73, mask.r);
    vec3 point = vec3(p.x, h, p.y);
    float lit = visibility(point, vec3(0., 1., 0.));
    if (water >= .999) {
        vec3 ocean = bayOcean(p, ray, dist, footprint, lit);
        // Resolve the near shore from two coarser coastline masks, so only
        // the first few metres of water catch the broken foam line.
        if (footprint < 6.) {
            float coast = 1. - textureLod(sampler2D(groundMask, bayLinear), uv, 1.65).r;
            if (coast > .012) {
                float t = frame.forwardTime.w;
                float chop = lattice(p * .24 + vec2(.13 * t, -.24 * t)).x;
                float ripple = sin(41. * coast + chop * 4. - t * 1.5);
                float band = smoothstep(.07, .39, coast) * (.038 + .14 * smoothstep(.24, .95, ripple + chop));
                ocean += band * (1. - smoothstep(2., 6., footprint)) *
                         (skylight() + lit * sunlight(0.) * max(.0, frame.sun.y));
            }
        }
        return ocean;
    }
    vec2 stepX = vec2(spacing, 0.);
    vec2 slope = vec2(bayHeight(p + stepX, lod) - bayHeight(p - stepX, lod),
                      bayHeight(p + stepX.yx, lod) - bayHeight(p - stepX.yx, lod)) /
                 (spacing * 2.);
    vec3 n = normalize(vec3(-slope.x, 1., -slope.y));
    vec3 photo = textureGrad(sampler2D(bayPhoto, bayAniso), uv, dx / baySpan, dy / baySpan).rgb;
    vec2 core = p - vec2(3000., 300.);
    float urban = 1. - smoothstep(1650., 2035., max(abs(core.x), abs(core.y)));
    if (urban < 1.)
        photo = localImage(photo, p, dx, dy, footprint);
    if (urban > 0.) {
        vec3 detail =
            textureGrad(sampler2D(downTown, bayAniso), core / 4096. + .5, dx / 4096., dy / 4096.).rgb;
        photo = mix(photo, detail, urban);
    }
    vec2 data = textureLod(sampler2D(streets, bayLinear), uv, max(0., lod + .85)).rg;
    float distEdge = data.r * 25.5 - 12.8;
    float width = data.g * 25.5;
    float road = smoothstep(-max(.42, footprint * .5), max(.42, footprint * .5), distEdge);
    road *= 1. - smoothstep(3., 14., footprint);
    float noise = lattice(p * .24).x;
    float grain = lattice(p * 2.54).x * (1. - smoothstep(.12, .81, footprint));
    vec3 albedo = photo * .96 + vec3(.014, .013, .010);
    // The ortho contains static shadows. Lift them before dynamic sunlight
    // and preserve fine high-frequency detail through the material blend.
    albedo += vec3(.023, .022, .018) * exp(-dot(photo, vec3(3.)));
    albedo *= 1. + (.074 * noise + .13 * grain) * (1. - smoothstep(.9, 5., footprint));
    float grass = mask.g * (1. - smoothstep(2., 36., footprint));
    albedo = mix(albedo, albedo * vec3(.80, .92, .76) + vec3(.007, .023, .003), grass);
    if (road > .0) {
        vec3 asphalt = vec3(.106, .102, .097) * (1. + .09 * noise + .145 * grain);
        float shoulder = 1. - smoothstep(.09, .49 + footprint, abs(distEdge - .47));
        float divider = 1. - smoothstep(.045, .17 + footprint * .46, abs(width - distEdge));
        asphalt += vec3(.31, .31, .285) * shoulder * .42;
        asphalt += vec3(.50, .365, .116) * divider * smoothstep(4.6, 6., width) * .65;
        albedo = mix(albedo, asphalt, road * .79);
    }
    float ao = 1. - .58 * mask.b;
    float direct = max(0., dot(n, frame.sun.xyz));
    if (lit > .0)
        lit *= hillLight(p, h, footprint);
    vec3 light = skylight() * vec3(1.39, 1.22, 1.) * ao + sunlight(.001 * h) * direct * lit;
    vec3 result = albedo * light;
    if (frame.sun.y < .06) {
        float night = 1. - smoothstep(-.12, .06, frame.sun.y);
        // Inferred streetlights are spaced along actual street polylines.
        // Preserve illumination at a distance as individual pools merge.
        float lamp = 1. - mask.a;
        float led = smoothstep(.34, .72, lattice(p * .0043).x);
        vec3 tint = mix(vec3(1., .52, .21), vec3(.76, .84, 1.), led);
        vec3 pool = tint * lamp * (.084 + .58 * lamp * lamp * lamp) * (.61 + .39 * road);
        result += night * (pool + vec3(.009, .005, .002) * road + vec3(.012, .007, .004) * mask.b);
    }
    if (water > 0.)
        result = mix(result, bayOcean(p, ray, dist, footprint, lit), water);
    return result;
}
#endif
