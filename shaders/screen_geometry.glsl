#ifndef FROG_SCREEN_GEOMETRY
#define FROG_SCREEN_GEOMETRY
layout(set = 0, binding = 1) uniform sampler2D sceneColor;
layout(set = 0, binding = 2) uniform sampler2D sceneDepth;
float depthAt(vec2 uv) {
    return frame.viewport.w / (textureLod(sceneDepth, uv, 0.).r + frame.viewport.w / 75000000.);
}
vec3 viewPoint(vec2 uv, float z) {
    return vec3((uv * 2. - 1.) * vec2(frame.rightTan.w, frame.upTan.w), 1.) * z;
}

vec3 surfaceNormal(vec2 uv, vec3 p, float stepM, out float confidence) {
    vec2 px = 1. / frame.viewport.xy;
    vec2 ex = vec2(px.x, 0.);
    vec2 ey = vec2(0., px.y);
    vec3 l = viewPoint(uv - ex, depthAt(uv - ex)) - p, r = viewPoint(uv + ex, depthAt(uv + ex)) - p;
    vec3 t = viewPoint(uv - ey, depthAt(uv - ey)) - p, b = viewPoint(uv + ey, depthAt(uv + ey)) - p;
    vec3 dy = abs(t.z) < abs(b.z) ? -t : b;
    vec3 dx = abs(l.z) < abs(r.z) ? -l : r;
    confidence = 1. - smoothstep(.065 + 22.*stepM, .24 + 84.*stepM, max(abs(dx.z), abs(dy.z)));
    return normalize(cross(dy, dx));
}
bool distantSurface(float z) {
    return z > 4200. || frame.site.w == 0. || (frame.site.w == 1. && frame.bay.w == 0.);
}
vec2 indirectOrigin() {
    // The same jittered member of each four-by-four block is used for
    // horizon integration and its subsequent depth check.
    float i = mod(frame.sampleInfo.w, 4.);
    return vec2(1.5) + vec2(mod(i, 2.), floor(i * .5));
}
vec2 indirectUV(vec2 cell) {
    return min(cell * 4. + indirectOrigin(), frame.viewport.xy - .5) / frame.viewport.xy;
}
#endif
