#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "swell.glsl"

layout(location=0) out vec2 local;
layout(location=1) flat out vec3 profile;

uint scatter(uint x){
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x>>16);
}
float noise01(uint x) {
    return float(scatter(x)&0xffffffu)/16777216.;
}
void main(){
    uint id=uint(gl_InstanceIndex);
    bool snow=id>=65536u;
    bool broad=(id&65535u)>=8192u;
    float side=broad?64.:16.;
    float size=noise01(id+80213u);
    float speed=noise01(id+166781u);
    vec3 random=vec3(noise01(id),noise01(id+261149u),noise01(id+374009u));
    float windScale=snow?.74:.46+.085*(speed-.5);
    float sink=snow?(.61+1.21*speed):(6.3+4.38*speed);
    float t=frame.wind.w;
    vec2 drift=windScale*(frame.wind.xy*t+frame.advection.xy);
    vec2 wind=windScale*frame.wind.xy;
    if(snow){
        float phase=TAU*random.x+t*(.48+speed);
        drift+=vec2(cos(phase),sin(.73*phase))*(.17+.38*size);
        wind+=vec2(-sin(phase),cos(.73*phase))*.23;
    }
    mat3 axes=tangentToEarth();
    // Wrap in the same Earth-fixed domain as ocean waves. Both box sizes
    // divide 8192 so the CPU origin reduction is invisible across a seam.
    vec3 displacement=vec3(drift.x,-sink*t-frame.eye.y,drift.y);
    vec3 phase=(axes*displacement-frame.surfaceOrigin.xyz)/side;
    vec3 p=transpose(axes)*((fract(random+phase)-.5)*side);
    float dist=length(p);
    vec4 clip=frame.viewProj*vec4(p,1.);
    float top=frame.weather.y+(snow?470.:335.);
    if(clip.w<.45 || dist>.5*side || abs(clip.x)>clip.w*1.32 || abs(clip.y)>clip.w*1.32 ||
       p.y+frame.eye.y>top) {
        gl_Position=vec4(0.,0.,-1.,1.);
        local=vec2(1.);
        profile=vec3(0.);
        return;
    }
    float visible=1.-smoothstep(side*.378,side*.50,dist);
    if(broad)visible*=smoothstep(4.1,7.3,dist);
    visible*=smoothstep(.55,1.92,dist)*(1.-smoothstep(frame.weather.y,top,p.y+frame.eye.y));
    // Project the endpoints of the exposure in camera space, including
    // motion towards the lens. The solar and world clocks are independent.
    vec3 v=vec3(wind.x,-sink,wind.y);
    vec4 travel=frame.viewProj*vec4(v,0.);
    vec2 delta=(travel.xy-clip.xy*(travel.w/clip.w))*frame.viewport.xy*(.5/clip.w);
    float lengthPx=length(delta);
    vec2 dir=lengthPx>.01?delta/lengthPx:vec2(0.,1.);
    float shutter=snow?.011:mix(.0061,.0035,smoothstep(-.10,.43,frame.sun.y));
    float span=min(lengthPx*shutter,(snow?.014:.021)*frame.viewport.y);
    float physical=snow?.0024+.0065*size*size:.00043+.00134*size*size;
    float radius=physical*frame.viewport.y/(2.*clip.w*frame.upTan.w);
    float width=clamp(radius+.54,.64,snow?5.4:1.26);
    // Fast drops spread their radiance across the exposure. A defocused
    // foreground streak should never read as a hard silver rod.
    float spread = smoothstep(2., 17., span);
    if(!snow)
        width += spread * .42;
    float opacity=min(1.,(radius+.14)/width)*(snow?.89:.26-.12*spread)*(.48+.52*size);
    // Only a small fraction of near drops have a surface tangent which
    // returns the bright vault or disk into the lens during the exposure.
    if (!snow)
        opacity *= .61 + .98 * pow(noise01(id+74407u), 5.);
    opacity*=visible*(snow?frame.advection.z:frame.wind.z);
    vec2 corners[6]=vec2[](vec2(-1.,-1.),vec2(1.,-1.),vec2(-1.,1.),
                           vec2(1.,-1.),vec2(1.,1.),vec2(-1.,1.));
    vec2 q=corners[gl_VertexIndex];
    float halfLen=.5*span+width;
    vec2 offset=dir*(q.y*halfLen)+vec2(-dir.y,dir.x)*(width*q.x);
    gl_Position=clip;
    gl_Position.xy+=offset*clip.w*(2./frame.viewport.xy);
    local=q*vec2(1.,halfLen/width);
    profile=vec3(halfLen/width-1.,opacity,snow?1.:0.);
}
