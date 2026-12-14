#version 450
#extension GL_GOOGLE_include_directive : require
#define FROG_TREE_SHADOW
#include "leaves.glsl"
void main() {
    foliage(fade);
}
