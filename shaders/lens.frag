#version 450
layout(set = 0, binding = 4) uniform sampler2D radiance;
layout(location = 0) out vec4 reduced;
void main() {
    // A subpixel source can fall on either side of a four-pixel block.
    // Overlap the reductions with a tent kernel before the wide pass.
    vec2 px = 1. / vec2(textureSize(radiance, 0));
    vec2 uv = gl_FragCoord.xy * 4. * px;
    const vec4 offset = vec4(-2.75, -.916667, .916667, 2.75);
    const vec4 weight = vec4(.125, .375, .375, .125);
    vec3 c = vec3(0.);
    for (int j = 0; j < 4; ++j)
        for (int i = 0; i < 4; ++i)
            c += weight[i] * weight[j] * textureLod(radiance, uv + vec2(offset[i], offset[j]) * px, 0.).rgb;
    float peak = max(c.r, max(c.g, c.b));
    reduced = vec4(c / (1. + .012 * peak), 1.);
}
