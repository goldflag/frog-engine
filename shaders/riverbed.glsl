#ifndef FROG_RIVERBED
#define FROG_RIVERBED
#include "district.glsl"
#include "pages.glsl"
#include "apron_grade.glsl"
layout(set = 0, binding = 33) uniform texture2DArray vectorMasks;
layout(set = 0, binding = 53) uniform texture2DArray channelMasks;

// The encoded basin index is categorical. Evaluate each neighbour
// independently before filtering the elevation, as in lakeGround().
float lakeCorner(uint index, uint code, float h){
    uint id=code>>3u;
    if(id==0u)return h;
    float level=tableLane(atlas.lakeLevels[index*8u+(id>>2u)],id&3u);
    if(level<=-10000.)return h;
    float amount=float(code&7u);
    return mix(h,level+.08*(7.-amount),smoothstep(0.,6.,amount));
}
float lakeSurface(uint index,vec3 st,float h){
    vec2 grid=clamp(st.xy*512.-.5,vec2(0.),vec2(511.));
    vec2 base=min(floor(grid),vec2(510.));
    vec2 f=grid-base;
    vec4 taps=textureGather(sampler2DArray(channelMasks,bayLinear),vec3((base+1.)/512.,st.z),1);
    if(dot(taps,vec4(1.))==0.)return h;
    uvec4 codes=uvec4(taps*255.+.5);
    return mix(mix(lakeCorner(index,codes.w,h),lakeCorner(index,codes.z,h),f.x),
               mix(lakeCorner(index,codes.x,h),lakeCorner(index,codes.y,h),f.x),f.y);
}

// Flatten a narrow terrace directly behind a mapped shore. Elevation
// mosaics often contain the upper promenade, deck of a bridge, or canopy
// on the water side. The same function supports vertices and foundations.
float riverbed(vec2 angle, float d, float h) {
    if(frame.site.w!=4. || d>=11000.)
        return h;
    if (atlas.apron.w > 0.)
        h = apronGrade(angle, d, h);
    vec2 mt=mercatorOffset(angle)*2.;
    uint index=vectorPage(mt);
    if(index==missingPage)
        return h;
    vec3 st=vec3(fract(mt),float(index));
    float fade=atlas.transform[index].w*(1.-smoothstep(6500.,11000.,d));
    if(atlas.lakeLevels[index*8u].x>0.)
        h=mix(h,lakeSurface(index,st,h),fade);
    if (atlas.water.y <= 0.) {
        if (h <= 0. || (atlas.lakeColors[index*8u].x & 1u) == 0u)
            return h;
        // A nonzero shelter byte identifies rivers and inland water.
        // Keep this correction in sync with CityStream::ground.
        vec2 wet = textureLod(sampler2DArray(vectorMasks,bayLinear),st,0.).gb;
        return h * (1. - fade * smoothstep(.08,.55,wet.x - 1.5*wet.y));
    }
    if(h>=atlas.water.x+80.)return h;
    float broad=textureLod(sampler2DArray(channelMasks,bayLinear),st,2.).r;
    float wet=textureLod(sampler2DArray(channelMasks,bayLinear),st,0.).r;
    float wide=textureLod(sampler2DArray(channelMasks,bayLinear),st,4.).r;
    float terrace=mix(h, atlas.water.x+atlas.water.w-.14, max(smoothstep(.025,.19,broad),smoothstep(.073,.37,wide)));
    float bed=mix(terrace,atlas.water.x,smoothstep(.06,.52,wet));
    return mix(h,bed,atlas.water.y*fade);
}
#endif
