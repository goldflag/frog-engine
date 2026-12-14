#ifndef FROG_WAVE_MASK
#define FROG_WAVE_MASK
#include "terrain_height.glsl"
#include "sea.glsl"
#include "shoreline.glsl"
layout(set = 0, binding = 16) uniform texture2D groundMask;

// Apply the same water body, fetch and shoreline attenuation to geometry
// and to the origin of each spray plume. Order is long, middle, short.
vec3 waveMask(vec2 angle, vec2 mt, float h, out vec2 shoal) {
    shoal = vec2(0.);
    vec2 bay = bayPosition(angle);
    float city = bayWeight(bay);
    float wet = 0.;
    float shelter = 0.;
    float shore = 0.;
    if (city < 1.) {
        wet = deepOcean(angle, h);
        if (frame.site.w == 4.) {
            uint slot = vectorPage(mt * 2.);
            if (slot != missingPage) {
                vec3 st = vec3(fract(mt * 2.), float(slot));
                vec2 water = textureLod(sampler2DArray(vectorMasks, bayLinear), st, 0.).gb;
                float fade = atlas.transform[slot].w;
                wet = mix(wet, smoothstep(.75, 1., water.x), fade);
                // Exclude rivers, marinas and harbours with small craft
                // from long-wave displacement, preserving their waterline.
                shelter = max(smoothstep(.01, .94, water.y), atlas.water.y > 0. ? .71 : 0.) * fade;
                shore = 1. - textureLod(sampler2DArray(vectorMasks, bayLinear), st, 3.).g;
            }
        }
    }
    float damping = 1.;
    if (city > 0.) {
        vec2 uv = bay / baySpan + .5;
        float mask = textureLod(sampler2D(groundMask, bayLinear), uv, 0.).r;
        vec2 inset = surveyUV(bay);
        vec4 stack = vec4(0.);
        if (inSurvey(inset)) {
            stack = surveyAt(inset,.0);
            mask = mix(mask,smoothstep(-.5,1.8,stack.y),stack.w);
        }
        wet = mix(wet, smoothstep(.76, 1., mask), city);
        float cover = bayShelter(bay);
        if (hasCoast()) {
            vec3 field = exposedShore(shoreAt(bay),stack);
            cover = waveShelter(cover, field);
            float zone = surfZone(field) * city;
            if (zone > .001 && field.x > 0.) {
                Breaker surf = breaker(bay, field);
                shoal.x = surf.height * zone * smoothstep(0., 6., field.x);
                shoal.y = smoothstep(.41,.91,surf.cap) * smoothstep(.068,.55,surf.height) * zone;
                damping = 1. - .90 * zone;
            }
        }
        shelter = mix(shelter, cover, city);
        shore = mix(shore, 1. - textureLod(sampler2D(groundMask, bayLinear), uv, 2.).r, city);
    }
    shoal *= frame.ocean.x * wet;
    return seaWeights(shelter, shore) * vec3(damping, mix(.50,1.,damping),1.) * (frame.ocean.x * wet);
}
#endif
