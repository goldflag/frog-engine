#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
layout(set = 0, binding = 4) uniform sampler2D image;
layout(location = 0) out vec4 color;
void main() {
    vec2 px = 1. / frame.viewport.xy;
    vec2 uv = gl_FragCoord.xy * px;
    vec3 c = textureLod(image, uv, 0.).rgb;
    vec3 a = textureLod(image, uv + vec2(px.x, 0.), 0.).rgb;
    vec3 b = textureLod(image, uv - vec2(px.x, 0.), 0.).rgb;
    vec3 d = textureLod(image, uv + vec2(0., px.y), 0.).rgb;
    vec3 e = textureLod(image, uv - vec2(0., px.y), 0.).rgb;
    vec3 mid = .25 * (a + b + d + e);
    // Modest contrast recovery after reprojection. Limit ringing at wires
    // and the horizon. Instruments are composited after this stage.
    c += clamp((c - mid) * .31, -.09 * c, .04 + .08 * c);
    if (frame.sun.y < .04 && frame.site.w == 1. && frame.eye.y < 5000.) {
        // Soft glare from lamps and bright windows. Work on resolved
        // radiance so subpixel lights don't flicker in the filter.
        vec3 glow = max(mid - .11, 0.) * 2.;
        for (int i = 0; i < 6; i++) {
            float angle = float(i) * 1.047198;
            vec2 offset = vec2(cos(angle), sin(angle));
            vec3 nearTap = textureLod(image, uv + px * offset * 2.4, 0.).rgb;
            vec3 farTap = textureLod(image, uv + px * vec2(offset.y, -offset.x) * 5.2, 0.).rgb;
            glow += max(nearTap - .13, 0.) + .38 * max(farTap - .13, 0.);
        }
        float night = 1. - smoothstep(-.14, .04, frame.sun.y);
        c += .028 * night * glow * (1. - smoothstep(2600., 5000., frame.eye.y));
    }
    color = vec4(c, 1.);
}
