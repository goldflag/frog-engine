#version 450
#extension GL_GOOGLE_include_directive : require
#include "district.glsl"

layout(location=0) in vec4 ends;
layout(location=1) in vec4 back;
layout(location=2) in vec4 grade;
layout(location=0) out vec3 origin;
layout(location=1) flat out vec3 normal;
layout(location=2) out vec3 uv;
layout(location=3) flat out uvec3 style;
layout(constant_id=0) const bool depthPass=false;

void main() {
    // Each span shares its two end profiles with its neighbours. Keep the
    // mitres as explicit coordinates so bends survive the reflection pass.
    int f=gl_VertexIndex/6;
    const int corner[6]=int[](0,1,2,0,2,3);
    int c=corner[gl_VertexIndex%6];
    bool s=c==1 || c==2, t=c>=2;
    bool end=f>=4 ? f==5 : s;
    bool rear=f<2 ? f==1 : (f<4 ? t : s);
    bool upper=(f==2 || f==3) ? f==2 : t;
    vec2 start=rear?back.xy:ends.xy;
    vec2 finish=rear?back.zw:ends.zw;
    vec2 p=end ? finish : start;
    float y=upper?grade.y:grade.x;
    origin=vec3(p.x,atlas.water.x+y,p.y);
    vec2 delta=ends.zw-ends.xy;
    vec2 dir=length(delta)>.0001?normalize(delta):vec2(1.,0.);
    vec2 n=vec2(dir.y,-dir.x);
    normal=f<2 ? vec3(n.x,0.,n.y)*(f==0?1.:-1.) :
           f<4 ? vec3(0.,f==2 ? 1.:-1.,0.) : vec3(dir.x,0.,dir.y)*(f==4 ? -1.:1.);
    vec2 along=p-ends.xy;
    uv=vec3(grade.z+dot(dir,along),f==2 || f==3 ? -dot(n,along) : y,grade.y-y);

    // Style.x is also the low-frequency colour for mirror.frag.
    uint city=uint(grade.w)&3u, kind=uint(grade.w)>>2;
    // Turned iron shafts and the two halves of a lantern use six
    // radial strips. Each end is seated inside the adjoining collar.
    if(kind==6u || kind==9u || kind==10u || kind==11u){
        const vec2 ring[6]=vec2[](vec2(1.,0.),vec2(.5,.8660254),vec2(-.5,.8660254),
                                  vec2(-1.,0.),vec2(-.5,-.8660254),vec2(.5,-.8660254));
        vec2 r0=ring[f], r1=ring[(f+1)%6];
        vec2 r=s?r1:r0;
        vec2 centre=(ends.xy+ends.zw+back.xy+back.zw)*.25;
        float width=kind==9u?1.:((kind==6u)==t?1.:.48);
        vec2 world=centre+.5*width*(r.x*delta+r.y*(ends.xy-back.xy));
        origin=vec3(world.x,atlas.water.x+(t?grade.y:grade.x),world.y);
        vec2 side=normalize(r0+r1);
        vec2 radial=dir*side.x+n*side.y;
        normal=normalize(vec3(radial.x,kind==9u?0.:kind==6u?-.44:.44,radial.y));
        uv=vec3(grade.z+float(f)/6.+(s?1./6.:0.),origin.y,0.);
    }
    const uint stones[4]=uint[](0xb0a08au,0xaca697u,0x908c80u,0x827f79u);
    uint rgb=stones[city];
    if(kind==1u)rgb=city==0u?0xd1bd9eu:0xbdb9aau;
    if(kind==2u)rgb=city==2u?0x454b4bu:0x343737u;
    if(kind==3u)rgb=city==2u?0x919995u:0x834f3fu;
    if(kind==4u)rgb=0x89847du;
    if(kind==5u)rgb=0x514338u;
    if(kind==7u)rgb=0x324048u;
    if(kind==8u)rgb=0xd5d2c7u;
    if(kind==9u || kind==11u)rgb=0x303735u;
    if(city==3u && (kind==3u || kind==2u))rgb=0x2f3639u;
    bool lamp=kind==6u || kind==10u;
    if(lamp)rgb=city==0u?0xffc879u:city==2u?0xcaeadcu:city==3u?0xfff4deu:0xffe7c5u;
    style=uvec3(rgb,city,lamp?9u:32u+kind);
    gl_Position=depthPass?shadowPosition(origin):projectObject(origin);
}
