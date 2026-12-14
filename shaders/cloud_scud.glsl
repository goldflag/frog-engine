#ifndef FROG_CLOUD_SCUD
#define FROG_CLOUD_SCUD
#include "cloud_field.glsl"
#include "uplift_grid.glsl"
layout(rgba16f, binding=46) uniform image2DArray cloudLight;

vec4 upliftAt(vec2 offset) {
    int side=imageSize(cloudLight).x/2;
    vec2 uv=offset/upliftPitch()+upliftPhase()+.5*float(side)-.5;
    if(any(lessThan(uv,vec2(0.))) || any(greaterThanEqual(uv,vec2(side-1))))
        return vec4(0.);
    ivec3 p=ivec3(ivec2(uv),6);
    vec2 f=fract(uv);
    vec4 a=imageLoad(cloudLight,p);
    vec4 b=imageLoad(cloudLight,p+ivec3(1,0,0));
    vec4 c=imageLoad(cloudLight,p+ivec3(0,1,0));
    vec4 d=imageLoad(cloudLight,p+ivec3(1,1,0));
    return mix(mix(a,b,f.x),mix(c,d,f.x),f.y);
}
// Fraction of the local column, moisture surplus, and inverse depth.
// Main and shadow rays share this lookup, including the depressed base.
vec3 cloudColumn(vec2 offset,float altitude) {
    vec4 terrain=upliftAt(offset);
    float drop=.92*mountainLayer()*terrain.y;
    float inverseDepth=1./max(1.,frame.weather.z+drop);
    float h=(altitude-frame.weather.y+drop)*inverseDepth;
    float forcing=.227*terrain.x*(1.-.83*smoothstep(.35,.91,frame.weather.x));
    forcing*=1.-smoothstep(3650.,6500.,frame.weather.z);
    return vec3(h,forcing,inverseDepth);
}


// Ragged fragments in the moist layer below the main condensation level.
// Their drift follows the slower wind near the surface. The coarse field
// also casts the low cloud's shadow on streets and terrain.
float scudDensity(CloudField field, vec3 delta, float h, float detail) {
    vec3 wind = field.eastUpSouth * vec3(cloudTravel().x, 0., cloudTravel().y);
    vec3 shear = field.eastUpSouth * vec3(frame.wind.x,0.,frame.wind.y);
    vec3 q = (field.origin + delta + .24*wind - shear*(7.3*h)) * (1./8192.);
    vec4 roll = vapor(q.zxy + .23);
    vec4 lump = vapor(q.yzx * 3. + .089 * (roll.gbr-.5));
    float humid = .32*roll.r + .21*roll.a + .21*lump.r + .18*lump.g + .08*lump.b;
    float ceiling = .186 * h*h + .113*smoothstep(.7,1.,h);
    float floorH = .056 + .18 * (.5 - roll.b);
    float floorProfile = .175 * (1. - smoothstep(floorH,.31,h));
    float shape = humid - (.690 - .473*frame.scud.x) - ceiling - floorProfile;
    if (detail>0. && shape>-.11) {
        vec4 curl = vapor(q * 11. + .142*(lump.arg-.5));
        vec4 wisps = vapor(q.xzy * 33. + .174*(curl.gbr-.5));
        shape += detail * (.216*(curl.g-.47) + .115*(curl.r-.5) +
                           .068*(wisps.g-.47) + .063*(wisps.a-.5));
    }
    float filterWidth = .024*(1.-detail);
    return smoothstep(-.014-filterWidth,.097+filterWidth,shape) *
           smoothstep(.0,.084,h) * (1.-smoothstep(.85,1.,h)) * smoothstep(.0,.19,frame.scud.x);
}
#endif
