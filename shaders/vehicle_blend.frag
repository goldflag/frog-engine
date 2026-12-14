#version 450
#extension GL_GOOGLE_include_directive : require
#include "atmosphere.glsl"
#include "light.glsl"
layout(location = 0) in vec3 origin;
layout(location = 1) flat in vec3 normal;
layout(location = 2) in vec3 uv;
layout(location = 3) flat in uvec3 style;
layout(location = 0) out vec4 color;

// The hull spreads the foam sheet with distance aft. Water-anchored
// turbulence breaks the outer wave fronts into short curls and lets
// the underlying river and its specular reflections show through.
float foamCoverage(vec2 st, vec2 p) {
    float t = frame.forwardTime.w;
    float u = abs(st.x), v = clamp(st.y, 0., 1.);
    vec3 swell = lattice(p * .27 + vec2(.24, .12) * t);
    vec2 curled = p + .38 * vec2(-swell.z, swell.y);
    float body = lattice(curled * .81 + vec2(.36, .16) * t).x;
    float bubbles = lattice(curled * 3.78 - vec2(.32, .18) * t).x;
    float streak = sin(52. * (v + .24 * u) + 4. * swell.x);
    float crest = abs(u - .80 + .12 * sqrt(v) + .123 * swell.x + .08 * body + .026 * streak);
    float arms = (1. - smoothstep(.012, .114 + .09 * v, crest)) * (.54 + .24 * streak);
    float propeller = (1. - smoothstep(.08, .75 - .41 * v, u)) * (.93 - .68 * v);
    float froth = .50 * swell.x + .76 * body + .52 * bubbles;
    float foam = max(arms, propeller) * (1. + .88 * froth) + .43 * froth;
    return clamp(foam, 0., .97) * (1. - smoothstep(.32, 1., v)) * (1. - smoothstep(.83, 1., u));
}
void main() {
    vec3 delta = relativePoint(origin);
    float dist = max(.01, length(delta));
    if (style.z == 26u) {
        if ((style.x & 65536u) != 0u) {
            // Static fixtures reserve the high tint bit on steep slopes.
            float shade = (style.y & 0x80000000u) == 0u ? .73 : .0;
            float r = length(uv.xy);
            shade *= 1.-smoothstep(.19,.98,r);
            color = vec4(.0011,.0013,.0016,shade*(1.-smoothstep(31.,78.,dist)));
            return;
        }
        // Two lobes per axle meet the broader shadow of the underbody.
        // The contact centres follow the wheelbase, including the offset
        // rear axle of a bus, through a pair of bytes on the footprint.
        vec2 xy = abs(uv.xy);
        uint code = uv.y < 0. ? style.x : (style.x >> 8u);
        float axle = float(code & 255u) / 255.;
        vec2 d = (xy - vec2(.563, axle)) / vec2(.116, .085);
        float tyre = exp(-dot(d, d));
        float r = length(max(xy - vec2(.429, .566), vec2(.0)) / vec2(.531, .412));
        float body = 1. - smoothstep(.0, .91, r);
        float opacity = min(.962, .774 * body + .481 * tyre);
        color = vec4(.0006, .0008, .0011, opacity * (1. - smoothstep(62., 186., dist)));
        return;
    }
    vec2 p = origin.xz;
    if (frame.site.w == 4.)
        p = mercatorOffset((p - frame.site.xy) / vec2(frame.site.z, 6371000.)) * 2860.;
    float foam = foamCoverage(uv.xy, p);
    float direct = max(0., dot(normal, beamDirection())) * visibility(origin, normal);
    vec3 sun = beamLight(origin.y * .001) * sunTransmission(delta);
    vec3 sky = surfaceSky(origin.y,delta.xz) * vec3(1.55, 1.29, 1.05);
    vec3 bubbles = vec3(.71, .79, .77) * (sky + sun * direct);
    color = displayColor(aerialPerspective(bubbles, delta / dist, dist * .001, origin.y * .001, 1.));
    color.a = foam;
}
