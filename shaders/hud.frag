#version 450
layout(set = 0, binding = 3) uniform sampler2D atlas;
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 color;
layout(location = 0) out vec4 outColor;

void main() {
    // Twelve texels span the glyph distance range. Keep a thin, soft keyline
    // for contrast over snow even when the text is scaled up on Retina.
    vec2 footprint = fwidth(uv) * vec2(textureSize(atlas, 0));
    float scale = max(max(footprint.x, footprint.y), 0.01);
    float d = (texture(atlas, uv).r - 0.5) * 12.0;
    float ink = smoothstep(-0.68, 0.52, d / scale);
    float shadow = 0.92 * (1.0 - ink) * smoothstep(-min(scale * 1.65, 6.0), 0.0, d);
    float alpha = ink + shadow;
    outColor = vec4(color.rgb * ink / max(alpha, 0.00001), alpha * color.a);
}
