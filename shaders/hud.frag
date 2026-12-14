#version 450
layout(set = 0, binding = 3) uniform sampler2D atlas;
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 color;
layout(location = 0) out vec4 outColor;

void main() {
    // Negative texture coordinates select vector primitives. Each uses
    // the same alpha blend and pixel footprint as the text draw.
    vec2 footprint = fwidth(uv) * vec2(textureSize(atlas, 0));
    if (uv.x < -0.5) {
        bool line = uv.x < -7.0;
        bool ring = !line && uv.x < -3.5;
        float d = line ? abs(uv.y) : length(uv + vec2(ring ? 5.0 : 2.0, 0.0));
        float pixel = max(length(vec2(dFdx(d), dFdy(d))), .001);
        float a = 1.0 - smoothstep(1.0 - pixel, 1.0, d);
        if (ring) a *= smoothstep(.724 - pixel, .724, d);
        outColor = vec4(color.rgb, a * color.a);
        return;
    }
    // Twelve texels span the glyph distance range. Keep a thin, soft keyline
    // for contrast over snow even when the text is scaled up on Retina.
    float scale = max(max(footprint.x, footprint.y), 0.01);
    bool panel = uv.x > 1.5;
    float d = (textureLod(atlas, uv - vec2(panel ? 2.0 : 0.0, 0.0), 0.0).r - 0.5) * 12.0;
    float ink = smoothstep(panel ? -0.46 : -0.64, 0.55, d / scale);
    float shadow = panel ? 0.0 : 0.92 * (1.0 - ink) * smoothstep(-min(scale * 1.65, 6.0), 0.0, d);
    float alpha = ink + shadow;
    outColor = vec4(color.rgb * ink / max(alpha, 0.00001), alpha * color.a);
}
