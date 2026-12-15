#ifndef FROG_REGIONAL
#define FROG_REGIONAL
#include "pages.glsl"
#include "district.glsl"

// Separate survey pyramids. The first seven levels address 256 px images
// at z14–20 in pagePhoto. The last five address 512 px DEMs at z13–17.
layout(set=0, binding=58) uniform texture2DArray surveyDEM;
layout(set=0, binding=59, std140) uniform RegionalTable {
    uvec4 limits;
    uvec4 pages[12 * 64];
} region;

bool regionalPage(vec2 mt, int z, int level, float zoom, out vec3 uv, out float weight) {
    int scale = 1 << (z - 13);
    vec2 delta = mt * float(scale);
    ivec2 key = ivec2(frame.mercator.xy) * scale + ivec2(floor(delta));
    uvec4 row = region.pages[level*64 + (key.y & 7)*8 + (key.x & 7)];
    if (row.z == 0u || any(notEqual(uvec2(key),row.xy)))
        return false;
    vec2 f = fract(delta);
    vec4 ease = smoothstep(0., .12, vec4(f.x, 1.-f.x, f.y, 1.-f.y));
    vec4 edge = mix(unpackUnorm4x8(row.w), vec4(1.), ease);
    float alpha = float((row.z >> 8u) & 255u) / 255.;
    weight = min(alpha, min(min(edge.x,edge.y), min(edge.z,edge.w))) *
             smoothstep(float(z-1), float(z), zoom);
    uv = vec3(f, float((row.z & 255u) - 1u));
    return weight > .0001;
}

vec4 regionalImage(vec2 angle, float dist, float footprint, int first, inout float displayedZoom) {
    if (region.limits.x == 0u || dist > 28000.) return vec4(0.);
    vec2 mt = mercatorOffset(angle);
    float zoom = log2(156367.87 * frame.globe.x / max(.07,max(footprint*.78,dist/1750.)));
    vec3 color = vec3(0.);
    float levels = 0.;
    float remaining = 1.;
    for (int z=min(int(region.limits.x),int(ceil(zoom))); z>=first && remaining>.0001; --z) {
        vec3 uv;
        float weight;
        if (!regionalPage(mt,z,z-14,zoom,uv,weight)) continue;
        vec4 sampleData = textureLod(pagePhoto,uv,0.);
        weight *= sampleData.a;
        color += remaining * weight * sampleData.rgb;
        levels += remaining * weight * float(z);
        remaining *= 1.-weight;
    }
    // Use the exact same fades, edge weights and coverage holes for the
    // tile-level overlay as for the aerial colour.
    if (frame.world.w == 3.)
        displayedZoom = levels + remaining * displayedZoom;
    return vec4(color, 1.-remaining);
}
vec3 regionalPhoto(vec2 angle, float dist, float footprint, vec3 base, int first, inout float displayedZoom) {
    vec4 overlay = regionalImage(angle,dist,footprint,first,displayedZoom);
    return overlay.rgb + (1.-overlay.a)*base;
}
vec3 regionalPhoto(vec2 angle, float dist, float footprint, vec3 base, int first) {
    float unused = 0.;
    return regionalPhoto(angle,dist,footprint,base,first,unused);
}

float surveyMetres(vec3 uv) {
    uv.xy = clamp(uv.xy, vec2(.5/512.), vec2(511.5/512.));
    return textureLod(sampler2DArray(surveyDEM,bayLinear),uv,0.).r * (65535./8.);
}

// Evaluate derivatives within each survey before blending. Differing
// survey dates and datums should not introduce false slopes on a seam.
vec4 regionalRelief(vec2 angle, float dist, float footprint, vec4 base, bool gradients) {
    if (region.limits.y == 0u || dist > 18000.) return base;
    vec2 mt = mercatorOffset(angle);
    float metres = 78183.935 * cos((.5 - frame.globe.w) * PI - angle.y);
    float zoom = log2(metres / max(.25,max(footprint,dist/1152.)));
    vec4 result = vec4(0.);
    float remaining = 1.;
    for (int z=min(int(region.limits.y),int(ceil(zoom))); z>=13 && remaining>.0001; --z) {
        vec3 uv;
        float weight;
        if (!regionalPage(mt,z,z-13+7,zoom,uv,weight)) continue;
        vec4 detail = vec4(surveyMetres(uv),0.,0.,0.);
        if (gradients) {
            float stepM = metres / float(1 << z);
            vec3 du = vec3(1./512.,0.,0.);
            float west = surveyMetres(uv-du), east = surveyMetres(uv+du);
            float north = surveyMetres(uv-du.yxz), south = surveyMetres(uv+du.yxz);
            detail.yz = vec2(east-west,south-north) / (2.*stepM);
            detail.w = (detail.x - .25*(west+east+north+south)) / stepM;
        } else if (dist < 260.) {
            // As with the global DEM, do sub-texel interpolation in float
            // near the camera for stable pavement and vegetation placement.
            vec2 grid = clamp(uv.xy * 512. - .5, 0., 511.);
            vec2 cell = min(floor(grid),vec2(510.));
            vec2 f = grid-cell;
            vec4 taps = textureGather(sampler2DArray(surveyDEM,bayLinear),vec3((cell+1.)/512.,uv.z),0);
            vec2 row = mix(taps.wz,taps.xy,f.y);
            float preciseH = mix(row.x,row.y,f.x) * (65535./8.);
            detail.x = mix(preciseH,detail.x,smoothstep(120.,260.,dist));
        }
        result += detail * (remaining * weight);
        remaining *= 1.-weight;
    }
    return result + remaining * base;
}
float regionalHeight(vec2 angle, float dist, float h) {
    return regionalRelief(angle,dist,0.,vec4(h,0.,0.,0.),false).x;
}
#endif
