#ifndef FROG_COLOR
#define FROG_COLOR
#include "frame.glsl"

// Temporal rendering preserves scene radiance until after the history filter.
// With direct MSAA the scene shader writes to the sRGB attachment itself.
layout(constant_id = 2) const bool temporalScene = false;
const vec3 photopic = vec3(.2126,.7152,.0722);

float cloudVeil() {
    float below = 1. - smoothstep(frame.weather.y, frame.weather.y + max(frame.weather.z,1.), frame.eye.y);
    return below * frame.stream.w * smoothstep(.32,.91,frame.weather.x);
}
float baseExposure() {
    if (frame.metering.x > 0.)
        return 1.;
    // Solar elevation sets a useful exposure even on a complete camera cut.
    // Keep weather transitions continuous and use a stable aperture in orbit.
    float daylight = smoothstep(-.11,.05,frame.sun.y);
    float low = 1. - smoothstep(.015,.49,frame.sun.y);
    float fog = smoothstep(.38,1.12,frame.weather.w);
    float sky = 1.88 + low*1.03 + cloudVeil()*(1.55-1.59*fog);
    float base = mix(3.67,sky,daylight);
    return mix(base,1.87,smoothstep(8000.,46500.,frame.eye.y));
}

// Continuous camera response with a shallow toe and long shoulder.
// Blend the per-channel and luminance responses. This protects saturated
// blues and warm highlights from a hard trip to the white point.
vec3 filmResponse(vec3 x) {
    return x*(x+.035)/(x*(x+.211)+.177);
}
vec4 develop(vec3 radiance,float exposure) {
    vec3 x = max(radiance,vec3(0.)) * (exposure*min(frame.sun.w,1024.));
    float shade = (1.-smoothstep(.01,.46,frame.sun.y)) * smoothstep(-.257,-.056,frame.sun.y);
    float cover = cloudVeil();
    // Partial chromatic adaptation, retaining the warmth of the golden hour.
    if (frame.metering.x == 0.) {
        float canopy = cover * smoothstep(-.06,.23,frame.sun.y);
        x *= vec3(.992-.058*shade-.008*canopy,1.,1.025+.080*shade-.012*canopy);
    }
    float intensity = dot(x,photopic);
    vec3 color = filmResponse(x);
    vec3 invariantHue = x * ((intensity+.047)/(intensity*(intensity+.224)+.179));
    float shoulder = smoothstep(.44,1.9,intensity);
    vec3 mapped = mix(color,invariantHue,.24*(1.-shoulder));
    float gray = dot(mapped,photopic);
    float chroma = 1.-.15*shoulder-.043*cover;
    mapped = max(mix(vec3(gray),mapped,chroma),vec3(0.));
    // The swapchain converts to sRGB. Dither by roughly one code value.
    float dither = fract(52.982 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5;
    return vec4(clamp(mapped + (dither / 255.0) * (1.96 * sqrt(mapped) + 0.045), 0.0, 1.0), 1.0);
}

vec4 toneMap(vec3 linear) {
    return develop(linear,baseExposure());
}
// A resolved cloud can completely hide the surface that wrote depth.
// Carry only the fraction of the displayed light still due to that surface
// into the local-light resolve. This state is private to the fragment.
float surfaceFraction = 1.;
vec4 displayColor(vec3 linear) {
    float hint = surfaceFraction < .99 ? .25 + .25 * surfaceFraction : 1.;
    return temporalScene ? vec4(clamp(linear, 0., 64.), hint) : toneMap(linear);
}
#endif
