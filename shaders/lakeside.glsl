#ifndef FROG_LAKESIDE
#define FROG_LAKESIDE
#include "materials.glsl"
#include "grass.glsl"

// The map's filtered water mask spans several metres on the ground.
// Narrow it at eye level and replace the exposed strip of summer aerial
// colour with silty gravel, last year's litter and the local vegetation.
float lakeEdge(inout vec3 surface,vec4 land,vec2 angle,float h,float level,float footprint,
               float dist,float lit,float sunY){
    float near=1.-smoothstep(.76,4.2,footprint);
    if(near==0.)return land.g;
    float above=h-level;
    if(above>1. && land.g==0.)return 0.;
    float pixel=min(footprint,dist*(3.*frame.upTan.w/frame.viewport.y));
    vec2 st=fract(mercatorOffset(angle)*2.);
    float broad=grassField(st,256u)-.5;
    float delta=grassField(st,2048u)-.5;
    vec3 scatter=textureLod(rockMap,st*256.,max(0.,log2(pixel*74.+.001))).xyz-.5;
    float grit=dot(scatter,vec3(.11,.51,.51));
    float fuzz=.075*broad+.082*delta+.061*grit;
    float margin=land.g-.414-2.4*max(.0,above-.04)+fuzz;
    float w=clamp(.103*footprint,.004,.47);
    float water=mix(land.g,smoothstep(-w,w,margin),near);
    float shore=smoothstep(.0,.09,land.g+.048+.067*delta+.11*grit);
    float exposure=(1.-smoothstep(.095,.45,above-.09*broad-.052*delta-.10*grit));
    float edgeWeight=near*(1.-smoothstep(.13,.56,land.r))*shore*exposure;
    if(edgeWeight>.0 && water<1.){
        float soaked=smoothstep(.03,.46,land.g+.15*grit+.17*delta);
        float growth=smoothstep(-.20,.28,broad+.41*delta-.60*land.g+.12*grit);
        vec3 tint=mix(vec3(.117,.090,.065),vec3(.074,.078,.033),growth);
        tint*=1.+.38*broad+.32*delta+.61*grit;
        vec2 tilt=vec2(0.);
        if(pixel<.32 && hasScans()){
            SurfaceScan bed=detailScan(hasDetailScans()?shingleScan:graniteScan,st*683.,pixel*.39);
            SurfaceScan soil=detailScan(forestScan,mat2(819.,548.,-548.,819.)*st,pixel*.50);
            float leaf=clamp(.27+.54*delta+.46*growth,.04,.93);
            float sharp=1.-smoothstep(.067,.32,pixel);
            tint*=mix(vec3(1.),mix(bed.color,soil.color,leaf),sharp);
            tilt=sharp*mix(bed.slope,soil.slope,leaf);
        }
        tint*=1.-.59*soaked;
        float direct=lit*max(0.,sunY+dot(tilt,beamDirection().xz)*.61);
        vec3 daylight=surfaceSky(h)*vec3(1.13,1.08,.92);
        vec3 radiance=tint*(daylight+direct*beamLightAt(h*.001,sunY));
        surface=mix(surface,radiance,edgeWeight);
    }
    return water;
}
#endif
