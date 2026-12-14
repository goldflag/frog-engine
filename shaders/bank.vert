#version 450
#extension GL_GOOGLE_include_directive : require
#include "district.glsl"

layout(location=0) in vec4 anchor;
layout(location=1) in vec4 span;
layout(location=2) in vec4 style;
layout(location=0) out vec3 point;
layout(location=1) out vec3 local;
layout(location=2) flat out vec4 traits;
layout(location=3) out vec2 texcoord;
layout(location=4) flat out vec4 variation;
layout(constant_id=0) const bool depthPass=false;

vec3 random3(uint seed) {
    uvec3 v=seed+uvec3(46301u,731017u,517673u);
    v=(v^(v>>16u))*0x7feb352du;
    v=(v^(v>>15u))*0x846ca68bu;
    return vec3((v^(v>>16u))>>8u)*(1./16777216.);
}
const ivec2 corners[6]=ivec2[](ivec2(0,0),ivec2(1,0),ivec2(1,1),ivec2(0,0),ivec2(1,1),ivec2(0,1));

void main(){
    int patchIndex=gl_VertexIndex/6;
    ivec2 q=corners[gl_VertexIndex%6];
    uint key=floatBitsToUint(anchor.w);
    traits=style;
    vec3 seed=random3(key+uint(patchIndex));
    variation=vec4(anchor.y,seed.x,0.,0.);
    vec2 side=span.xy, inland=vec2(side.y,-side.x);
    float width=span.z,height=span.w;
    texcoord=vec2(q);
    if(style.x==0.){
        int k=(patchIndex+q.x)&7;
        int layer=patchIndex/8+q.y;
        // Neighbouring facets share every displacement, even at the
        // azimuth seam. A varied dip breaks up the top of the outcrop.
        vec3 corner=random3(key+uint(k));
        vec3 chip=random3(key+uint(k+layer*17));
        float a=.78539816*(float(k)+.45*corner.x)+anchor.w;
        float ring=layer<2?1.:layer==2?.91:layer==3?.57:0.;
        float h=layer==0?-1.3:layer==1?.057:layer==2?.62:layer==3?.88:1.;
        float extent=ring*(.66+.40*corner.y+.12*chip.x);
        vec2 horizontal=vec2(cos(a),sin(a)*(.51+.30*style.w))*extent;
        float up=h+ring*(.29*(corner.z-.50)+.19*(chip.y-.46)+.46*(style.z-.5)*horizontal.x);
        vec2 offset=(side*horizontal.x+inland*horizontal.y)*width;
        local=vec3(offset.x,up*height,offset.y);
    }else{
        // Distinct crown sprays and reed leaves share a root point.
        // The low-discrepancy spiral avoids intersecting parallel fans.
        float a=2.3999632*float(patchIndex)+anchor.w*6.283185+.48*seed.y;
        float r=sqrt((float(patchIndex)+.5)/32.);
        vec2 arm=vec2(cos(a),sin(a));
        vec2 crossArm=vec2(arm.y,-arm.x);
        variation.zw=crossArm;
        float y=float(q.y),x=float(q.x)*2.-1.;
        vec2 flatPos;
        float rise;
        if(style.x==1.){
            float spike=patchIndex<3 ? 1. : 0.;
            float reach=(.52+.67*seed.y)*(1.-.55*r*r)+.30*spike;
            float bend=(.07+.85*r+.26*seed.z)*r;
            float halfWidth=mix(.073+.046*seed.z,.031,spike);
            flatPos=arm*width*(.16*r+(.19+.61*y)*bend)+crossArm*x*halfWidth;
            rise=mix(-.17,height*reach,y);
            texcoord=vec2(x,y);
            traits.y=spike;
        }else{
            float reach=(.60+.42*seed.z)*sqrt(1.-.77*r*r);
            float spread=width*(.22+.20*seed.y);
            float mid=step(.41,seed.z)*(.27+.22*seed.x);
            float v=mix(-.12+mid,.93,y);
            float twist=(seed.x-.5)*.83;
            flatPos=arm*width*(r*(.22+.78*v)+twist*x*spread*.43)+crossArm*x*spread;
            rise=height*reach*v+twist*x*spread;
        }
        vec2 phase=anchor.xz-frame.advection.xy;
        float t=frame.wind.w;
        float gust=.67+.21*sin(dot(phase,vec2(.27,.17))+t*1.9)+.23*sin(t*3.1+seed.y*6.28);
        flatPos+=frame.wind.xy*max(rise,0.)*gust*(style.x==1.?.009:.004);
        local=vec3(flatPos.x,rise,flatPos.y);
    }
    point=anchor.xyz+local;
    gl_Position=depthPass?shadowPosition(point):projectObject(point);
}
