#version 450
layout(set = 0, binding = 0, std140) uniform Frame {
    mat4 viewProj;
    vec4 eye;
    vec4 rightTan;
    vec4 upTan;
    vec4 forwardTime;
    vec4 sun;
    vec4 viewport;
    vec4 world;
} frame;

layout(location = 0) in vec2 inPosition;
layout(location = 1) in vec2 inUv;
layout(location = 2) in vec4 inColor;
layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 color;

void main() {
    gl_Position = vec4(2.0 * inPosition / frame.viewport.xy - 1.0, 0.0, 1.0);
    uv = inUv;
    color = inColor;
}
