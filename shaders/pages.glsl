#ifndef FROG_PAGES
#define FROG_PAGES
#include "geography.glsl"
layout(set = 0, binding = 9) uniform sampler2DArray pageHeight;
layout(set = 0, binding = 10) uniform sampler2DArray pagePhoto;
const int pageMaxZoom = 15;
const float pageHeightScale = 65535. / 6.; // Matches TilePixels::unitsPerMetre.
struct Runway {
    vec4 track;
    vec4 section;
    vec4 marking;
};
layout(set = 0, binding = 12, std140) uniform PageTable {
    uvec4 pages[(pageMaxZoom - 5) * 64];
    uvec4 lightPages[2 * 64];
    uvec4 radiancePages[16];
    uvec4 runwayInfo;
    uvec4 runwayCells[64];
    Runway runways[32];
};
const float maxLat = 85.05112878;

// Zoom 13 tile units relative to the integer tile under the camera. Use a
// series near zero so metre-range changes survive Mercator's nonlinearity.
vec2 mercatorOffset(vec2 angle) {
    float c = max(.0001, frame.globe.x);
    float t = frame.globe.y / c;
    float y = angle.y;
    float dy;
    if (abs(y) < .01 * c) {
        dy = (y / c) * (1. - .5 * y * t + y * y * (1. + 2. * t * t) / 6.);
    } else {
        float yc = clamp((.5 - frame.globe.w) * PI - y, -1.48442223, 1.48442223);
        dy = (.5 - asinh(tan(yc)) / TAU) * 8192. - frame.mercator.y - frame.mercator.w;
        return vec2(angle.x * (8192. / TAU), dy) + frame.mercator.zw;
    }
    return angle * vec2(8192. / TAU, 0.) + vec2(0., dy * (8192. / TAU)) + frame.mercator.zw;
}
float pageLimit(vec2 angle, float footprint) {
    float c = max(.001, cos((.5 - frame.globe.w) * PI - angle.y));
    return min(float(pageMaxZoom), log2(156367.87 * c / max(1., footprint)));
}
struct PageSample {
    vec3 uv;
    float weight;
    float scale;
    float level;
    bool bathymetry;
    bool opticalDepth;
};
// Only survey pages carry negative soundings. Keep the input code
// intact through bilinear filtering and clamp the final ground sample
// to sea level, matching the CPU picker and ground-following camera.
float elevationCode(float raw, bool bathymetry) {
    return raw * pageHeightScale - (bathymetry ? 2048./6. : 0.);
}
float pageElevation(PageSample page, vec3 uv) {
    float raw = textureLod(pageHeight,uv,0.).r;
    if (page.opticalDepth) {
        // FCB3 gives the upper eight metres 128 codes per metre.
        // Land uses the standard scale and the same sea-level code.
        float code = raw * 65535. - 2048.;
        if (code < 0.) return min(code/128., -8. + (code+1024.)/16.);
    }
    return elevationCode(raw,page.bathymetry);
}
bool lookupPage(vec2 offset, int z, float lod, bool night, out PageSample value) {
    // Keep the integer tile and sub-tile offset separate. Promoting both
    // from z13 before adding avoids metre-sized jumps at high longitude.
    const int scale = 1 << (pageMaxZoom - 13);
    int shift = pageMaxZoom - z;
    int mask = (1 << shift) - 1;
    ivec2 origin = ivec2(frame.mercator.xy) * scale;
    vec2 sub = (vec2(origin & mask) + offset * float(scale)) / float(1 << shift);
    ivec2 key = (origin >> shift) + ivec2(floor(sub));
    key.x = key.x & ((1 << z) - 1);
    int index = (key.y & 7) * 8 + (key.x & 7);
    uvec4 page;
    if (night)
        page = lightPages[(z == 10 ? 0 : 64) + index];
    else
        page = pages[(z - 6) * 64 + index];
    if (page.z == 0u || any(notEqual(page.xy, uvec2(key))))
        return false;
    vec2 f = fract(sub);
    vec4 edges = unpackUnorm4x8(page.w);
    vec4 ease = smoothstep(vec4(0.), vec4(.12), vec4(f.x, 1. - f.x, f.y, 1. - f.y));
    vec4 w = mix(edges, vec4(1.), ease);
    float alpha = min(float((page.z >> 8u)&255u) / 255., min(min(w.x, w.y), min(w.z, w.w)));
    alpha *= smoothstep(float(z - 1), float(z), lod);
    uint slot = (page.z & 255u) - 1u;
    value.uv = vec3(f, float(slot));
    // The original elevation and image bytes stay in the cache. In
    // invalid elevation regions use the same parent as TileSet::sample.
    if (!night && (page.z & 65536u) != 0u)
        alpha *= textureLod(pagePhoto,value.uv,0.).a;
    value.weight = alpha;
    value.level = float(z);
    value.bathymetry = !night && (page.z & 131072u) != 0u;
    value.opticalDepth = (page.z & 262144u) != 0u;
    value.scale = exp2(-float(z)) * 156367.87 * max(.001, frame.globe.x);
    return alpha > .0001;
}
bool lookup(vec2 offset, int z, float lod, out PageSample value) {
    return lookupPage(offset,z,lod,false,value);
}
float poleFade(vec2 angle) {
    return 1. - smoothstep(84.7, maxLat, abs((frame.globe.w - .5) * 180. + angle.y * (180. / PI)));
}
#endif
