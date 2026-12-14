#ifndef FROG_BANK_MASK
#define FROG_BANK_MASK
layout(location=0) in vec3 point;
layout(location=1) in vec3 local;
layout(location=2) flat in vec4 traits;
layout(location=3) in vec2 texcoord;
layout(location=4) flat in vec4 variation;
#include "shoot.glsl"

// Mirrored, sun-facing and eye-facing passes cut identical profiles.
vec4 bankMask(){
    if(traits.x==0.)return vec4(.5,0.,0.,0.);
    float seed=variation.y;
    if(traits.x==2.)return leafSpray(texcoord,seed);
    float x=texcoord.x,y=texcoord.y;
    if(traits.y>.5){
        float bend=x+.22*sin(5.4*y+6.28*seed);
        float hull=smoothstep(.75,.79,y)*(1.-smoothstep(.914,.98,y));
        if(abs(bend)>.071+.24*hull || y>.985)discard;
        return vec4(.60,hull,bend,0.);
    }
    // Three narrow blades in each spray. Thin the tips and let the
    // central vein catch the light as each leaf twists.
    float wing=.06+.47*y+.28*y*y+.08*sin(seed*5.+y*3.);
    vec3 s=x+vec3(wing,0.,-wing)+(.10+.23*y)*sin(vec3(1.,2.,3.)+seed*6.283+y*3.);
    vec3 v=y/(.79+.21*fract(seed*vec3(13.1,27.2,33.9)));
    vec3 width=(.135+.068*fract(seed*vec3(25.,11.,65.)))*(1.-smoothstep(vec3(.36),vec3(1.),v));
    vec3 inside=width-abs(s);
    float thick=max(inside.x,max(inside.y,inside.z));
    if(thick<=0.)discard;
    float vein=smoothstep(.095,.13,thick);
    float fold=inside.x==thick?s.x:(inside.y==thick?s.y:s.z);
    return vec4(.55+.19*vein+.16*y+.22*sin(13.*seed+y*6.),0.,fold*4.,.21*vein);
}
#endif
