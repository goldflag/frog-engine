#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
layout(location=0) in vec4 startPoint;
layout(location=1) in vec4 endPoint;
layout(location=0) flat out vec4 endpoints;
layout(location=1) flat out vec4 power;

void main() {
    // An endpoint's height is MSL. Keep its actual reversed depth for
    // occlusion by the skyline and the nearer side of mountain ridges.
    vec3 a=startPoint.xyz, b=endPoint.xyz;
    a.y-=frame.eye.y+.5*frame.world.y*dot(a.xz,a.xz);
    b.y-=frame.eye.y+.5*frame.world.y*dot(b.xz,b.xz);
    vec4 x=frame.viewProj*vec4(a,1.), y=frame.viewProj*vec4(b,1.);
    float near=frame.viewport.w;
    if (max(x.w,y.w)<=near) {
        gl_Position=vec4(0.,0.,-1.,1.);
        endpoints=power=vec4(0.);
        return;
    }
    if (x.w<near)
        x=mix(x,y,(near-x.w)/(y.w-x.w));
    if (y.w<near)
        y=mix(y,x,(near-y.w)/(x.w-y.w));
    vec2 viewport=frame.viewport.xy;
    vec2 p=(x.xy/x.w+1.)*(.5*viewport);
    vec2 q=(y.xy/y.w+1.)*(.5*viewport);
    endpoints=vec4(p,q);
    power=vec4(startPoint.w,endPoint.w,length(a),length(b));
    vec2 axis=(q-p)/max(.001,length(q-p));
    const vec2 corners[6]=vec2[](vec2(-1.,-1.),vec2(1.,-1.),vec2(-1.,1.),
                                 vec2(-1.,1.),vec2(1.,-1.),vec2(1.,1.));
    vec2 corner=corners[gl_VertexIndex];
    gl_Position=corner.x>0. ? y : x;
    vec2 padding=axis*corner.x+vec2(-axis.y,axis.x)*corner.y;
    gl_Position.xy+=padding*(2.*max(6.,.008*viewport.y)/viewport)*gl_Position.w;
}
