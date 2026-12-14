#version 450
#extension GL_GOOGLE_include_directive : require
#include "atmosphere.glsl"

layout(location = 0) out vec4 color;
void main() {
    color = displayColor(background(viewRay()));
}
