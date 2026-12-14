#ifndef FROG_TERRAIN_HEIGHT
#define FROG_TERRAIN_HEIGHT
#include "pages.glsl"
#include "regional.glsl"
#include "survey.glsl"
#include "airfields.glsl"
layout(set = 0, binding = 1) uniform sampler2D heights;
layout(set = 0, binding = 4) uniform sampler2D detailHeight;
#include "riverbed.glsl"

float streamedHeight(vec2 angle, float d) {
    float result = 0.;
    float parent = 1.;
    if (frame.stream.y > 0. && poleFade(angle) > 0.) {
        vec2 mt = mercatorOffset(angle);
        float lod = pageLimit(angle, max(frame.viewport.z, d / 1152.));
        for (int z = min(pageMaxZoom, int(ceil(lod))); z >= 6 && parent > .0001; --z) {
            PageSample page;
            if (!lookup(mt, z, lod, page))
                continue;
            float alpha = page.weight * poleFade(angle);
            float sampleH = textureLod(pageHeight, page.uv, 0.).r;
            float rangeM = max(d, abs(max(0.,elevationCode(sampleH,page.bathymetry)) - frame.eye.y));
            if (rangeM < 260.) {
                // Some R16_UNORM filters quantise the interpolated height in
                // 1/6 m steps. Match TileSet::sample near the eye to keep
                // road markings straight and walkers on the same surface.
                vec2 grid = clamp(page.uv.xy * 256. - .5, 0., 255.);
                vec2 base = min(floor(grid), vec2(254.));
                vec2 f = grid - base;
                vec4 taps = textureGather(pageHeight, vec3((base + 1.) / 256., page.uv.z), 0);
                vec2 row = mix(taps.wz, taps.xy, f.y);
                float accurate = mix(row.x, row.y, f.x);
                sampleH = mix(accurate, sampleH, smoothstep(120., 260., rangeM));
            }
            result += parent * alpha * max(0.,elevationCode(sampleH,page.bathymetry));
            parent *= 1. - alpha;
        }
    }
    if (parent > .0001)
        result += parent * textureLod(earthDEM, mapUV(angle), 0.).r * 65535.;
    return result;
}

// Sample a terrain mesh vertex before open-ocean displacement. Small ground
// objects interpolate these same heights over the mesh's triangle split.
float terrainHeight(vec2 offset, vec2 angle, vec2 p) {
    float weight = alpsWeight(p);
    float dist = length(offset);
    float d = max(abs(offset.x), abs(offset.y));
    float h = 0.;
    if (weight > 0.) {
        float mip = max(0., log2(max(1., d) / 7800.));
        h = textureLod(heights, p / frame.world.x + .5, mip).r * 65535.;
        float fine = swissWeight(p, dist);
        if (fine > 0.) {
            float detailMip = max(0., log2(max(1., d) / 2400.));
            h = mix(h, textureLod(detailHeight, p / frame.eye.w + .5, detailMip).r * 65535., fine);
        }
    }
    vec2 bay = bayPosition(angle);
    float city = bayWeight(bay);
    if (weight < 1. && city < 1.)
        h = mix(streamedHeight(angle, dist), h, weight);
    if (city < 1.)
        h = regionalHeight(angle,dist,h);
    if (city > 0.) {
        float local = bayHeight(bay, max(0., log2(max(1., d) / 2350.)));
        float rangeM = max(d, abs(local - frame.eye.y));
        if (rangeM < 380.) {
            // Some R16_UNORM filters round the interpolated height back
            // to decimetres. A straight stripe on Valencia then zigzags
            // across the mesh. Gather at the centre of four texels and
            // interpolate in float, matching the CPU and nearby roots.
            vec2 grid = clamp(bay / 6. + 2047.5, 0., 4095.);
            vec2 base = min(floor(grid), vec2(4094.));
            vec2 f = grid - base;
            vec4 taps = textureGather(sampler2D(bayElevation, bayLinear), (base + 1.) / 4096., 0);
            vec2 row = mix(taps.wz, taps.xy, f.y);
            float preciseHeight = mix(row.x, row.y, f.x) * 6553.5;
            local = mix(preciseHeight, local, smoothstep(180., 380., rangeM));
        }
        if (local > .5)
            local = mix(local,regionalHeight(angle,dist,local),smoothstep(.5,3.,local));
        h = mix(h, surveyHeight(bay,d,local), city);
    }
    h = riverbed(angle,d,h);
    return runwayInfo.x == 0u ? h : gradedHeight(angle,dist,h);
}

float meshHeight(vec2 offset) {
    vec2 angle = angularDelta(groundNormal(offset));
    return terrainHeight(offset, angle, chartLocation(angle));
}

// The closest terrain ring has no morph. Sample the same three vertices
// as patchIndices(), including the back half of the cell on steep slopes.
// Evaluating the raw DEM at the root instead can leave it in midair.
float rootHeight(vec2 offset, out vec2 slope) {
    float pitch = frame.ocean.z;
    vec2 corner = floor((frame.grid.xy + offset) / pitch) * pitch - frame.grid.xy;
    if (dot(offset - corner, vec2(1.)) > pitch) {
        corner += pitch;
        pitch = -pitch;
    }
    float h = meshHeight(corner);
    slope = (vec2(meshHeight(corner + vec2(pitch, 0.)), meshHeight(corner + vec2(0., pitch))) - h) / pitch;
    return h + dot(offset - corner, slope);
}
#endif
