#version 450
layout(location = 0) in vec2 uv;
layout(location = 1) flat in vec3 tint;
layout(location = 0) out vec4 color;
void main() {
    float r2 = dot(uv, uv);
    float glow = exp(-r2 * 42.) + .127 * exp(-r2 * 5.1);
    color = vec4(tint * glow, glow);
}
