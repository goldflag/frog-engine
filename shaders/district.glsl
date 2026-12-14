#ifndef FROG_DISTRICT
#define FROG_DISTRICT
#include "frame.glsl"
#include "city_pages.glsl"
layout(set = 0, binding = 13) uniform texture2D bayElevation;
layout(set = 0, binding = 26) uniform sampler bayLinear;
const float baySpan = 24576.;
vec2 bayPosition(vec2 angle) {
    return frame.bay.xy + angle * vec2(frame.bay.z, 6371000.);
}
float bayWeight(vec2 xy) {
    return frame.bay.w * (1. - smoothstep(10800., 12200., max(abs(xy.x), abs(xy.y))));
}
float bayHeight(vec2 xy, float lod) {
    return textureLod(sampler2D(bayElevation, bayLinear), xy / baySpan + .5, lod).r * 6553.5;
}
// Expand the two local angular deltas instead of subtracting Earth-sized
// floats. Third order is submillimetre over the chart's visible footprint.
vec3 relativePoint(vec3 p) {
    vec2 d = (p.xz - frame.site.xy) / vec2(frame.site.z, 6371000.);
    vec2 s = d * (1. - d * d * (1. / 6.));
    float cosLat = frame.globe.x * (1. - .5 * d.y * d.y) + frame.globe.y * s.y;
    vec2 q = vec2(s.x * cosLat, s.y - .5 * frame.globe.y * cosLat * d.x * d.x);
    vec2 xz = q * (6371000. + p.y);
    return vec3(xz.x, p.y - frame.eye.y - .5 * (6371000. + p.y) * dot(q, q), xz.y);
}
layout(constant_id = 1) const bool mirrorPass = false;
vec4 mirrorClip(vec4 clip) {
    clip.xy *= frame.mirrorView.xy;
    clip.y += frame.mirrorView.z * clip.w;
    return clip;
}
vec4 projectObject(vec3 p) {
    if (mirrorPass)
        p.y = 2.*atlas.reflection.x-p.y;
    vec4 clip = frame.viewProj * vec4(relativePoint(p), 1.);
    return mirrorPass ? mirrorClip(clip) : clip;
}
vec2 lightOffset(vec3 p) {
    return (p.xz - frame.shadow.xy - p.y * (beamDirection().xz / max(.05, beamDirection().y))) * frame.shadow.z;
}
float shadowDepth(float y) {
    return (y + 64.) / (frame.site.w == 1. ? 768. : 5120.);
}
vec4 shadowPosition(vec3 p) {
    return vec4(2. * lightOffset(p), shadowDepth(p.y), 1.);
}

struct Building {
    vec4 center;
    vec4 axes;
    uvec4 mesh;
    uint seed, paint;
    float base, floorY;
    vec4 roof;
};
layout(set = 0, binding = 20, std430) readonly buffer Buildings {
    Building buildings[];
};
layout(set = 0, binding = 23, std430) readonly buffer Trees {
    uvec2 crowns[];
};
vec2 crownXZ(uint pos,uint index) {
    if(frame.site.w==4. && index>=atlas.offsets.w){
        vec2 local=(vec2(pos&65535u,pos>>16)-32768.)*(1./16.);
        return pagePosition(local,(index-atlas.offsets.w)/cityTrees);
    }
    return vec2(pos & 65535u, pos >> 16) * .375 - 12288.;
}
// Survey packs also use the high byte to assign conifers. Shuffle the
// variation bits before selecting detail or thinning a distant tree line.
float crownRank(uint traits) {
    return float(((traits >> 9u) * 0x9e3779b9u) >> 8u) * (1. / 16777216.);
}
// Matches VectorTree::censusPage(). The curbside flag is a random
// variation bit elsewhere.
bool censusPage(uint index) {
    uvec2 page = atlas.counts[(index - atlas.offsets.w) / cityTrees].xy;
    return page.x >= 4822u && page.x <= 4830u && page.y >= 6149u && page.y <= 6162u;
}
// Streamed cover outside the survey carries growth on the slope along
// with the root height. A millimetre-scale fixed point datum covers
// [-1, 16383) m. The remaining byte stores a fraction of full height.
uint slopePlacement(float altitude, float size) {
    uint ground = uint(clamp(round((altitude + 1.) * 1024.), 0., 16777215.));
    return (ground << 8u) | uint(round(255. * size));
}
vec2 slopeProfile(uint placement) {
    return vec2(float(placement >> 8u) / 1024. - 1., float(placement & 255u) / 255.);
}
// On a paged park survey, heights below the smallest detected tree
// describe patches in the shrub stratum. Exclude both census flags.
bool understorey(uint index, uint traits) {
    return frame.site.w == 4. && index >= atlas.offsets.w && (traits & 1023u) < 15u;
}
// The low, closed crowns of coastal forest can be wider than a
// temperate canopy of the same height. Include the footprint in culling.
float tropicalStand(uint traits, float z) {
    float latitude = (.5 - frame.globe.w) * 180. - degrees((z - frame.site.y) / 6371000.);
    float spread = float((traits >> 13u) & 7u);
    return (1. - smoothstep(23., 34., abs(latitude))) * smoothstep(1., 5., spread);
}
float branchRange(float rank, float height) {
    return 36. + 22. * rank + .90 * min(height, 32.);
}
float meshRange(uint index, uint traits, float rank, float height) {
    float distanceM = branchRange(rank, height);
    // Open palm fronds are visible against the sky well beyond the
    // distance at which the twigs of a dense crown merge into a mass.
    if (index >= atlas.geometry.z && index < atlas.geometry.w && (traits >> 30u) > 0u)
        distanceM *= (traits >> 30u) == 3u ? 1.78 : 3.1;
    return distanceM;
}
float crownRange(float rank, float height) {
    // At this distance only the largest boughs remain distinguishable.
    return min(298. + 162. * rank, 134. + 118. * rank + 5.2 * height);
}
float sprayRange(float rank) {
    return 118. + 74. * rank;
}
float crownHeight(uint traits) {
    return float(traits & 255u) * .25;
}
#endif
