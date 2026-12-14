#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
layout(set = 0, binding = 1) uniform sampler2D sceneColor;
layout(set = 0, binding = 2) uniform sampler2D sceneDepth;
layout(set = 0, binding = 3) uniform sampler2D history;
layout(location = 0) out vec4 outHistory;

float depthAt(vec2 uv) {
    return frame.viewport.w / (textureLod(sceneDepth, uv, 0.).r + frame.viewport.w / 75000000.);
}
vec3 viewPoint(vec2 uv, float z) {
    return vec3((uv * 2. - 1.) * vec2(frame.rightTan.w, frame.upTan.w), 1.) * z;
}
float occlusion(vec2 uv, float z) {
    if (z > 4200. || frame.site.w == 0. || (frame.site.w == 1. && frame.bay.w == 0.))
        return 1.;
    vec2 px = 1. / frame.viewport.xy;
    vec3 p = viewPoint(uv, z);
    vec2 ex = vec2(px.x, 0.);
    vec2 ey = vec2(0., px.y);
    // Use the less discontinuous one-sided derivatives around silhouettes.
    vec3 l = viewPoint(uv - ex, depthAt(uv - ex)) - p, r = viewPoint(uv + ex, depthAt(uv + ex)) - p;
    vec3 t = viewPoint(uv - ey, depthAt(uv - ey)) - p, b = viewPoint(uv + ey, depthAt(uv + ey)) - p;
    vec3 normal = normalize(cross(abs(t.z) < abs(b.z) ? -t : b, abs(l.z) < abs(r.z) ? -l : r));
    float angle = 6.2831853 * fract(52.982 * fract(dot(gl_FragCoord.xy, vec2(.06711056, .00583715))) +
                                    frame.sampleInfo.w * .618034);
    vec2 dir = vec2(cos(angle), sin(angle));
    float radius = clamp(7. * frame.viewport.y / (z * frame.upTan.w), 3., 72.);
    float total = 0.;
    for (int i = 0; i < 10; i++) {
        float f = (float(i) + .65) * .1;
        vec2 q = uv + round((1.32 + radius * f * f) * dir) * px;
        vec3 d = viewPoint(q, depthAt(q)) - p;
        float len = length(d);
        float cosAngle = dot(normal, d) / max(.0001, len);
        total += max(0., cosAngle - .07) * (1. - smoothstep(4., 24., len));
        dir = mat2(-.73737, .67549, -.67549, -.73737) * dir;
    }
    return 1. - min(.60, total * .175) * (1. - smoothstep(2100., 4200., z));
}
void main() {
    vec2 px = 1. / frame.viewport.xy;
    vec2 uv = gl_FragCoord.xy * px;
    vec4 sampleColor = texelFetch(sceneColor, ivec2(gl_FragCoord.xy), 0);
    // Faded terrain and the background share the same depth for history,
    // regardless of whether a distant patch reached the rasterizer.
    float z = sampleColor.a == 0. ? 75000000. : depthAt(uv);
    vec3 center = sampleColor.rgb;
    float ao = occlusion(uv, z);
    vec4 result = vec4(center * ao, log2(z));
    if (frame.sampleInfo.z > 0.) {
        vec3 p = viewPoint(uv, z);
        vec4 rel = vec4(p.z * frame.forwardTime.xyz + p.x * frame.rightTan.xyz - p.y * frame.upTan.xyz,
                        z < 1.e7 ? 1. : 0.);
        vec3 old = vec3(dot(frame.lastX, rel), dot(frame.lastY, rel), dot(frame.lastZ, rel));
        vec2 from = .5 + .5 * old.xy / max(.001, old.z);
        if (old.z > 0. && max(abs(from.x - .5), abs(from.y - .5)) < .5) {
            vec4 prev = textureLod(history, from, 0.);
            vec3 low = center, high = center;
            for (int k = 0; k < 8; k++) {
                const vec2 offsets[8] = vec2[](vec2(1, 0), vec2(0, 1), vec2(-1, 0), vec2(0, -1), vec2(1, 1),
                                               vec2(-1, -1), vec2(1, -1), vec2(-1, 1));
                vec3 v = textureLod(sceneColor, uv + offsets[k] * px, 0.).rgb;
                low = min(low, v);
                high = max(high, v);
            }
            // Rejection is strongest at disocclusions. Keep a small amount
            // of history on subpixel cables even when their depth alternates.
            float mismatch = abs(prev.a - log2(old.z));
            float moving = length((from - uv) * frame.viewport.xy);
            float stable = 1. - smoothstep(.015, .14, mismatch);
            float amount = mix(.72, .89, stable);
            amount *= 1. - .61 * smoothstep(1., 22., moving) * (1. - stable);
            amount *= 1. - .8 * smoothstep(45., 200., moving);
            // Occlusion can darken a shaded wall. It cannot darken the sky
            // exposed when the camera crosses the silhouette of a wall.
            float aoFloor = mix(.73, 1., smoothstep(1300., 4200., z));
            vec3 oldColor = clamp(prev.rgb, low * aoFloor - .002, high + .002);
            result.rgb = mix(center * ao, oldColor, min(frame.sampleInfo.z, amount));
        }
    }
    outHistory = result;
}
