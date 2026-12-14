#version 450
#extension GL_GOOGLE_include_directive : require
#include "color.glsl"
layout(location=0) in vec2 local;
layout(location=1) flat in vec3 profile;
layout(location=0) out vec4 color;
void main() {
    vec2 p=vec2(local.x,max(0.,abs(local.y)-profile.x));
    float edge=1.-smoothstep(.012,1.,dot(p,p));
    float streak = min(1.,profile.x);
    float end = abs(local.y)/(1.+profile.x);
    edge *= 1. - .56*streak*smoothstep(.26,1.,end);
    float day=smoothstep(-.15,.38,frame.sun.y);
    float light=.031+mix(.41,.86,profile.z)*day+.49*frame.lightning.w;
    vec3 tint=mix(vec3(.52,.59,.65),vec3(.79,.86,.94),profile.z);
    float weight=edge*profile.y;
    color=vec4(displayColor(tint*light).rgb,weight);
}
