#version 450
#extension GL_GOOGLE_include_directive : require
#include "color.glsl"
#include "weather.glsl"
layout(location=0) in vec2 local;
layout(location=1) flat in vec4 sprayData;
layout(location=2) flat in vec3 center;
layout(location=0) out vec4 color;

void main() {
    vec2 p = local;
    float radius = dot(p,p);
    if (radius >= 1.)
        discard;
    vec3 seed = vec3(sprayData.yz,sprayData.w*.23);
    vec2 travel = vec2(-.84*sprayData.w,.04*sprayData.w);
    vec4 eddy = vapor(seed + vec3(p * vec2(.47,.23) + travel, .0));
    vec4 detail = vapor(seed + vec3(p * vec2(1.95,.81) + travel*3.,.0) + .25*(eddy.arg-.5));
    float billow = .56*eddy.r + .19*eddy.g + .14*detail.r + .11*detail.b;
    float optical = smoothstep(.28,.74,billow-.19*radius) * (1. - smoothstep(.04,1.,radius));
    float beam = sunTransmission(center);
    float forward = max(.0,dot(normalize(center),beamDirection()));
    vec3 sky = skylight();
    vec3 light = mix(sky * vec3(1.97,1.73,1.48), vec3(dot(sky,photopic)*1.64),
                     .93*smoothstep(.34,.91,frame.weather.x));
    light *= 1.-.22*weatherRain();
    light += beamLight(.02) * beam * (.38+.84*pow(forward,9.));
    light += vec3(.43,.50,.68) * frame.lightning.w;
    float alpha = sprayData.x * optical * exp(-.0009 * length(center));
    color = vec4(displayColor(light).rgb,alpha);
}
