#version 450
#extension GL_GOOGLE_include_directive : require
#include "color.glsl"
#include "sun_direction.glsl"
layout(set = 0, binding = 4) uniform sampler2D image;
layout(set = 0, binding = 5) uniform sampler2D lens;
layout(set = 0, binding = 6) uniform sampler2D halo;
layout(set = 0, binding = 8) uniform sampler2D exposureMeter;
layout(location = 0) out vec4 color;

vec3 soft(sampler2D tex, float reduction) {
    vec2 px = 1. / vec2(textureSize(tex, 0));
    // Four bilinear taps evaluate a separable cubic B-spline. The
    // optical footprint is continuous as a lamp crosses a reduced pixel.
    vec2 p = gl_FragCoord.xy / reduction - .5;
    vec2 f = fract(p), g = 1. - f;
    vec2 a = (g*g*g) / 6.;
    vec2 b = (f*f*f) / 6.;
    vec2 left = a + vec2(2./3.) - f*f * (1. - .5*f);
    vec2 lo = (floor(p) + .5 - a / left) * px;
    vec2 hi = (floor(p) + 1.5 + b / (1. - left)) * px;
    vec3 v00 = textureLod(tex, lo, 0.).rgb;
    vec3 v01 = textureLod(tex, vec2(lo.x,hi.y), 0.).rgb;
    vec3 v10 = textureLod(tex, vec2(hi.x,lo.y), 0.).rgb;
    vec3 v11 = textureLod(tex, hi, 0.).rgb;
    return mix(mix(v11,v01,left.x),mix(v10,v00,left.x),left.y);
}

void main() {
    vec2 px = 1. / frame.viewport.xy;
    vec2 uv = gl_FragCoord.xy * px;
    vec3 c = textureLod(image, uv, 0.).rgb;
    vec3 a = textureLod(image, uv + vec2(px.x, 0.), 0.).rgb;
    vec3 b = textureLod(image, uv - vec2(px.x, 0.), 0.).rgb;
    vec3 d = textureLod(image, uv + vec2(0., px.y), 0.).rgb;
    vec3 e = textureLod(image, uv - vec2(0., px.y), 0.).rgb;
    vec3 mid = .25 * (a + b + d + e);

    // A narrow core and two broader lobes approximate the lens point
    // spread. Redistribute energy instead of adding a veil to flat skies.
    float night = 1. - smoothstep(-.13, .02, frame.sun.y);
    float scatter = .053 + night * .24 + frame.wind.z * frame.stream.w * .061;
    vec3 nearLight = soft(lens, 4.);
    vec3 wideLight = soft(halo, 16.);
    vec3 spill = mid * .32 + nearLight * .46 + wideLight * .22;
    vec3 detail = clamp((c - mid) * (.35 - .31 * night), -.11 * c, .009 + .15 * c);
    c = mix(c, spill, scatter) + detail;
    // The sensor's wider flare is visible around intensely lit storefronts,
    // projectors and signage, particularly under damp night air.
    vec3 glare = .113*nearLight + .145*wideLight;
    c += glare * (night*1.28+frame.wind.z*.19) * smoothstep(.006,.066,dot(glare,photopic));
    // A camera's edge processing recovers local contrast lost to optics
    // and resampling. Roll off the boost at hard silhouettes and luminous
    // sources, where a broad unsharp mask would leave a visible halo.
    float Y = dot(c,photopic);
    float local = dot(nearLight,photopic);
    float crisp = (Y-local) / (.007 + Y+local);
    c *= 1. + .65*crisp * (1.-smoothstep(.195,.46,abs(crisp))) * (1.-.72*night);
    vec4 meter = texelFetch(exposureMeter,ivec2(0),0);
    if (meter.w > .001) {
        vec3 sun = apparentSun(max(0.,frame.eye.y) * .001);
        vec2 tangent = (uv * 2. - 1.) * vec2(frame.rightTan.w,-frame.upTan.w);
        vec3 ray = normalize(frame.forwardTime.xyz + frame.rightTan.xyz * tangent.x + frame.upTan.xyz * tangent.y);
        float d = length(ray-sun);
        // Broad, low-energy wing of the solar glare. Unlike the screen
        // filters the falloff here is angular and respects optical zoom.
        float low = 1.-smoothstep(.021,.28,frame.sun.y);
        vec3 tint = mix(vec3(1.,.934,.787),vec3(1.,.463,.081),low);
        float wing = 1./(1.+410.*d*d);
        c += tint * meter.w * (1.44*wing*wing + .165*wing);
    }
    color = develop(c,meter.x);
}
