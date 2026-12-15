#ifndef FROG_BEAM_LOAD
#define FROG_BEAM_LOAD
#include "beam_grid.glsl"

vec4 readBeam(vec3 uv) {
    vec2 p = uv.xy*vec2(imageSize(cloudLight).xy) - .5;
    ivec3 at = ivec3(ivec2(p),int(uv.z));
    vec2 f = fract(p);
    vec4 a = imageLoad(cloudLight,at);
    vec4 b = imageLoad(cloudLight,at+ivec3(1,0,0));
    vec4 c = imageLoad(cloudLight,at+ivec3(0,1,0));
    vec4 d = imageLoad(cloudLight,at+ivec3(1,1,0));
    return mix(mix(a,b,f.x),mix(c,d,f.x),f.y);
}

vec4 skyColumn(vec3 p) {
    vec2 point = p.xz - beamDirection().xz*(p.y/max(.079,beamDirection().y));
    float radius = max(abs(point.x),abs(point.y));
    vec4 average = vec4(1. - smoothstep(.06,.91,frame.weather.x));
    if (radius >= .49*outerBeamSpan)
        return average;
    return mix(beamColumn(point,radius),average,
               smoothstep(.30*outerBeamSpan,.49*outerBeamSpan,radius));
}
#endif
