#ifndef FROG_SHOOT
#define FROG_SHOOT
layout(set = 0, binding = 28) uniform sampler2D foliageAtlas;

// The square pack stores four 256² shoots in tile twelve. The wide
// pack also carries their 512² originals in the rightmost four tiles.
bool wideFoliage() {
    return textureSize(foliageAtlas, 0).x == 4096;
}

vec2 foliageAddress(vec2 at) {
    return vec2(wideFoliage() ? .5 * at.x : at.x, at.y);
}

vec4 sampleShoot(vec2 variant, vec2 at, float lod) {
    vec2 start = vec2(4. + dot(variant, vec2(1., 2.)), 3.);
    vec2 wide = (start + at) * vec2(.125, .25);
    vec2 narrow = (vec2(0., 3.) + .5 * (variant + at)) * .25;
    return textureLod(foliageAtlas, wideFoliage() ? wide : narrow, lod);
}

// Recover reflectance, woody mask and leaf slope for the understory.
vec4 leafSpray(vec2 texcoord, float seed) {
    vec2 card = floor(2. * fract(seed * vec2(13., 41.)));
    float pixels = wideFoliage() ? 512. : 256.;
    vec2 dx = dFdx(texcoord) * pixels, dy = dFdy(texcoord) * pixels;
    float area = abs(dx.x * dy.y - dx.y * dy.x);
    float footprint = min(max(dot(dx, dx), dot(dy, dy)), 2.85 * area);
    float level = wideFoliage() ? 5. : 4.;
    float lod = clamp(.5 * log2(max(1., footprint)) - .25, 0., level);
    float pad = .51 * exp2(ceil(lod)) / pixels;
    vec4 leaf = sampleShoot(card, clamp(texcoord, pad, 1. - pad), lod);
    if (leaf.a < mix(.53, .29, lod / level))
        discard;
    vec3 sampleLeaf = leaf.rgb / max(.01, leaf.a);
    float wood = 1. - smoothstep(.12, .23, sampleLeaf.b);
    return vec4(sampleLeaf.b, wood, 2. * sampleLeaf.rg - 1.);
}
#endif
