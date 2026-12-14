#ifndef FROG_NIGHT_RADIANCE
#define FROG_NIGHT_RADIANCE
#include "pages.glsl"
#include "repeat.glsl"
layout(binding = 55) uniform texture2DArray roadLights;

// 2025 EOG VIIRS VNL. A 4x4 neighbourhood shares the lighting array
// with the vector pages. Mip two gives a local baseline and contrast
// over roughly two kilometres. The sixteen-texel gutters cover both
// bilinear footprints at page boundaries, including longitude +/-180.
float localRadiance(float base, vec2 angle, float pixel) {
    vec2 grid = mapUV(angle)*vec2(180.,90.);
    ivec2 key = ivec2(floor(grid));
    key.x = (key.x+180)%180;
    uvec4 entry = radiancePages[(key.y&3)*4 + (key.x&3)];
    if (entry.z==0u || any(notEqual(uvec2(key),entry.xy)))
        return base;
    float latitude = 90.-2.*grid.y;
    float latitudeFade = smoothstep(-65.,-64.,latitude)*(1.-smoothstep(74.,75.,latitude));
    float extent = max(abs(angle.x),abs(angle.y));
    float coverage = (float(entry.z>>8u)/255.)*latitudeFade*(1.-smoothstep(.025,.05,extent));
    if (coverage <= .001)
        return base;
    vec2 uv = (fract(grid)*480.+16.5)/512.;
    vec3 at = vec3(uv,float((entry.z&255u)-1u));
    float pitch = max(.23,frame.globe.x)*463.3;
    float level = clamp(log2(max(1.,pixel/pitch)),0.,3.);
    float point = textureLod(sampler2DArray(roadLights,repeatLinear),at,level).r;
    vec2 moments = textureLod(sampler2DArray(roadLights,repeatLinear),at,2.45).rg;
    float variance = max(0.,moments.y-moments.x*moments.x-.0017);
    float resolved = point + clamp(point-moments.x,-.08,.075)*smoothstep(.001,.018,variance);
    float nW = exp2(resolved*(255./27.))-1.;
    // The sensor measures upward emission integrated over each cell.
    // Route the light into roads, windows and point sources separately.
    float energy = min(6.5,max(0.,nW) * .020);
    return mix(base,energy,coverage);
}
#endif
