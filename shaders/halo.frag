#version 450
layout(set = 0, binding = 5) uniform sampler2D lens;
layout(location = 0) out vec4 reduced;
void main() {
    // Overlapping 8x8 tent with unit gain at the coarser scale. Pixel
    // centres are at +/-0.5, 1.5, 2.5 and 3.5 on the lens texture.
    vec2 px = 1. / vec2(textureSize(lens, 0));
    vec2 uv = gl_FragCoord.xy * 4. * px;
    const vec4 offset = vec4(-2.75, -.916667, .916667, 2.75);
    const vec4 weight = vec4(.125, .375, .375, .125);
    vec3 c = vec3(0.);
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 4; ++i)
            c += weight[i] * weight[j] * textureLod(lens, uv + vec2(offset[i], offset[j]) * px, 0.).rgb;
    reduced = vec4(c, 1.);
}
