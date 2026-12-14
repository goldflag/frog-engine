#version 450
#extension GL_GOOGLE_include_directive : require
#include "atmosphere.glsl"
#include "district.glsl"
#include "leaves.glsl"
#include "canopy.glsl"

layout(location=0) in vec3 point;
layout(location=4) in vec3 local;
layout(location=0) out vec4 reflected;
void main(){
    vec4 leaf=foliage(fade);
    if(point.y<atlas.reflection.x)discard;
    float wood=1.-smoothstep(.13,.22,leaf.b);
    float rank=float(tile.y&255u)/255.;
    float variance=float((tile.y>>17u)&255u)/255.;
    vec3 pigment=canopyPigment(variance,rank,leaf.b,point.y,smoothstep(.11,.91,local.y),(tile.y&256u)!=0u);
    pigment=seasonalLeaves(pigment,leaf.b,local);
    pigment=mix(pigment,vec3(.111,.090,.073),wood);
    vec3 n=normalize(local+vec3(.001,-.27,.001));
    float beam=clamp(.20+.63*dot(n,beamDirection()),0.,1.);
    vec3 rel=relativePoint(point);
    vec3 diffuse=surfaceSky(point.y,rel.xz);
    vec3 direct=beamLight(point.y*.001)*beam*sunTransmission(rel);
    vec3 color=pigment*(diffuse+direct)*(.65+.80*leaf.b);
    float mist=1.-exp(-length(rel)*.00014);
    reflected=vec4(mix(color,diffuse*vec3(2.3,1.83,1.35),mist),1.);
}
