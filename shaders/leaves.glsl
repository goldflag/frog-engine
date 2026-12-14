#ifndef FROG_LEAVES
#define FROG_LEAVES
layout(set = 0, binding = 28) uniform sampler2D foliageAtlas;
layout(location = 1) in vec2 uv;
layout(location = 2) flat in uvec2 tile;
layout(location = 5) flat in float fade;
layout(location = 6) in vec3 cap;

// The atlas stores coverage-weighted moments. Recover their mean after
// mip filtering, and keep all taps inside this tree's tile.
vec3 foliage(float coverage) {
    vec2 dx = dFdx(uv) * 512., dy = dFdy(uv) * 512.;
    float lod = clamp(.5 * log2(max(dot(dx, dx), dot(dy, dy))) - .29, 0., 6.);
    float border = exp2(ceil(lod)) * (.51 / 512.);
    vec2 offset = vec2(tile.x & 3u, tile.x >> 2);
    vec4 bud = textureLod(foliageAtlas, (offset + clamp(uv, border, 1. - border)) * .25, lod);
    if (cap.z > 0.) {
        vec2 st = clamp(cap.xy, border, 1. - border);
        vec4 crown = textureLod(foliageAtlas, (vec2(3.) + st) * .25, lod);
        if (max(abs(cap.x - .5), abs(cap.y - .5)) > .5)
            crown = vec4(0.);
        bud = mix(bud, crown, cap.z);
    }
    float cutoff = mix(.49, .35, smoothstep(1., 6., lod));
    if (bud.a < cutoff)
        discard;
    // Screen-space thinning avoids projecting huge stippled holes through
    // the canopy when the camera passes through a branch.
    if (coverage < 1.) {
        float keep =
            fract(52.982 * fract(dot(gl_FragCoord.xy, vec2(.06711056, .00583715)) + float(tile.x) * .131));
        if (keep >= coverage)
            discard;
    }
    return bud.rgb / bud.a;
}
#endif
