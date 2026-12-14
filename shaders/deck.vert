#version 450
#extension GL_GOOGLE_include_directive : require
#include "district.glsl"
// One instance per mapped crossing span. Deck, parapets and markings follow
// the same centreline and approach grades. No per-tile triangle buffers.
layout(location=0) in vec4 ends;
layout(location=1) in vec4 grade; // centre, near, far and width in metres
layout(location=2) in vec4 kind; // ramp lengths, flags and normal water elevation
layout(location=0) out vec3 origin;
layout(location=1) flat out vec3 normal;
layout(location=2) out vec3 uv;
layout(location=3) flat out uvec3 style;
layout(constant_id=0) const bool depthPass=false;

void main(){
    vec2 delta=ends.zw-ends.xy;
    float extent=max(length(delta),.01);
    vec2 axis=delta/extent, side=vec2(axis.y,-axis.x);
    uint flags=uint(kind.z);
    bool rail=(flags&1u)!=0u, path=(flags&4u)!=0u;
    int v=gl_VertexIndex;
    // Three consecutive strips, each with a deck, a pair of guardrails
    // and a centre stripe. The two final boxes are independent piers.
    int part=v/36, faceId=(v%36)/6;
    const int corners[6]=int[6](0,1,2,0,2,3);
    int q=corners[v%6];
    float a=(q==1||q==2)?.5:-.5;
    float b=q>1?.5:-.5;
    int line=part/4, member=part%4;
    float lo=line==0?-.16:(line==1?kind.x:extent-kind.y);
    float hi=line==0?kind.x:(line==1?extent-kind.y:extent+.16);
    float y0=line==0?grade.y:grade.x;
    float y1=line==2?grade.z:grade.x;
    float width=grade.w, height=path?.46:1.17;
    float across=0., level=-height*.5;
    uint color=rail?0x695647u:(path?0x91877au:0x555458u), material=3u;
    bool hide=(line==0 && kind.x<=0.) || (line==2 && kind.y<=0.);
    if(member==1 || member==2){
        height=rail?.32:.97;
        width=rail?.17:.31;
        across=(member==1?1.:-1.)*(rail?.76:grade.w*.5-width*.5);
        level=height*.5;
        color=rail?0x584f49u:0xb2b3acu;
        material=2u;
    }else if(member==3){
        height=.022;
        width=.17;
        level=.013;
        color=0xe5d6b2u;
        hide=hide||rail||path||grade.w<5.7||depthPass||mirrorPass;
    }
    if(part>=12){
        float at=extent*(part==12?.33333:.66667);
        lo=at-1.35; hi=at+1.35;
        y0=grade.x; y1=y0;
        width=grade.w*.72;
        height=max(1.,grade.x-kind.w+4.);
        level=-height*.5-.7;
        across=0.;
        color=0x958e84u;
        material=0u;
        hide=extent<73. || at<kind.x || at>extent-kind.y;
    }
    if(hide){
        gl_Position=vec4(0.,0.,-1.,1.);
        return;
    }
    int f=faceId%3;
    float s=faceId<3?1.:-1.;
    vec3 p=vec3(0.), n=vec3(0.);
    p[f]=s*.5;
    p[(f+1)%3]=a*s;
    p[(f+2)%3]=b;
    n[f]=s;
    float t=p.z+.5;
    float x=across+p.x*width;
    float z=mix(lo,hi,t);
    float y=level+p.y*height+mix(y0,y1,t);
    vec2 flatPos=ends.xy+axis*z+side*x;
    origin=vec3(flatPos.x,y,flatPos.y);
    n.z-=n.y*(y1-y0)/max(hi-lo,.1);
    normal=normalize(vec3(n.x*side.x+n.z*axis.x,n.y,n.x*side.y+n.z*axis.y));
    uv=vec3(x,z,0.);
    style=uvec3(color,4819u,material);
    gl_Position=depthPass?shadowPosition(origin):projectObject(origin);
}
