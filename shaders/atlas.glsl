#ifndef FROG_ATLAS
#define FROG_ATLAS
#include "pavement.glsl"
#include "bay.glsl"
#include "phenology.glsl"
layout(set=0,binding=33) uniform texture2DArray vectorMasks;
layout(set=0,binding=53) uniform texture2DArray channelMasks;

float lakeLevel(vec2 angle, out uint tint) {
    tint=0u;
    vec2 mt=mercatorOffset(angle)*2.;
    uint slot=vectorPage(mt);
    if(slot==missingPage || atlas.lakeLevels[slot*8u].x==0.)return -10000.;
    ivec3 ij=ivec3(fract(mt)*512.,slot);
    uint code=uint(texelFetch(sampler2DArray(channelMasks,bayLinear),ij,0).g*255.+.5);
    uint id=code>>3u;
    if(id==0u)return -10000.;
    uint item=slot*8u+(id>>2u);
    tint=tableLane(atlas.lakeColors[item],id&3u);
    return tableLane(atlas.lakeLevels[item],id&3u);
}
float lakeLevel(vec2 angle){
    uint unused;
    return lakeLevel(angle,unused);
}

vec4 vectorGround(vec2 angle, float footprint, out float coverage) {
    coverage=0.;
    const vec4 neutral=vec4(0.,0.,0.,128./255.);
    if(frame.site.w!=4. || footprint>180.)return neutral;
    // mercatorOffset is measured from an integer z13 tile even as level 15
    // elevation pages come and go. City geometry follows a separate z14 grid.
    vec2 mt = mercatorOffset(angle)*2.;
    uint slot=vectorPage(mt);
    if (slot==missingPage)return neutral;
    vec2 f=fract(mt);
    coverage=groundCoverage(slot,f)*(1.-smoothstep(70.,180.,footprint));
    float pitch=mapPitch();
    return textureLod(sampler2DArray(vectorMasks,bayLinear),vec3(f,float(slot)),clamp(log2(max(.01,footprint)/pitch),0.,5.));
}

// A line mapped as a stream occupies a fraction of a 4 m texel. Basin
// code two carries no water level. Recover its own filtered coverage so
// an adjacent river, reservoir or sea retains the full water model.
float brookCoverage(vec2 angle,float footprint) {
    vec2 mt=mercatorOffset(angle)*2.;
    uint slot=vectorPage(mt);
    if(slot==missingPage) return 0.;
    vec2 g=clamp(fract(mt)*512.-.5,vec2(0.),vec2(511.));
    vec2 base=min(floor(g),vec2(510.));
    vec2 f=g-base;
    vec3 p=vec3((base+1.)/512.,float(slot));
    ivec4 code=ivec4(textureGather(sampler2DArray(channelMasks,bayLinear),p,1)*255.+.5);
    bvec4 flag=equal(code,ivec4(2));
    if(!any(flag))return .0;
    vec4 water=textureGather(sampler2DArray(vectorMasks,bayLinear),p,1);
    vec4 taps=mix(vec4(0.),water,flag);
    float width=mix(mix(taps.w,taps.z,f.x),mix(taps.x,taps.y,f.x),f.y);
    return width*(1.-smoothstep(4.,15.,footprint));
}

// A tidal river and the sea share one moving surface. Neighbouring water
// samples estimate open fetch and gradually mix the estuary into the ocean.
// Always sample across page boundaries, never clamp to this tile's shoreline.
float waterShelter(vec2 angle, float coverage, float dist) {
    if (coverage < .02 || dist > 15500.)
        return 0.;
    vec2 toAngle = vec2(1. / max(.08, frame.globe.x), 1.) * frame.world.y;
    float wet = 0., protectedWater = 0., samples = 0.;
    for (int i = 0; i < 5; i++) {
        float valid;
        // Sample the centre and each side of two orthogonal axes.
        // A dynamically indexed local array spills to scratch on Metal.
        vec2 axis = i <= 2 ? vec2(194., 62.) : vec2(-62., 194.);
        vec2 offset = i == 0 ? vec2(0.) : (i & 1) == 1 ? -axis : axis;
        vec4 mask = vectorGround(angle + offset * toAngle, 108., valid);
        // Missing neighbours in a streaming chart provide no evidence of land.
        float weight = smoothstep(.01, .52, valid);
        float w = mask.g * weight;
        samples += weight;
        wet += w;
        protectedWater += mask.b * w;
    }
    float enclosed = 1. - smoothstep(.44, .98, wet / max(.2, samples));
    float river = smoothstep(.12, .92, protectedWater / max(.2, wet));
    // Tidal channels are often tagged as ocean all the way up to the docks.
    // Even across a broad estuary there is little room for long swell.
    float basin = max(.64 * river, .71 * atlas.water.y);
    float blocked = mix(.31, 1., max(river, atlas.water.y));
    float shelter = mix(basin, 1., blocked * enclosed);
    return coverage * shelter * (1. - smoothstep(9400., 15500., dist));
}

vec3 vectorSurface(vec3 color,vec4 land,float coverage,vec2 angle,vec3 ray,vec2 dx,vec2 dy,float footprint,float dist,float h,vec2 valley,out float gloss){
    gloss=0.;
    if(coverage<=0. || frame.world.w==2.)return color;
    float grass=smoothstep(.07,.91,land.b)*(1.-smoothstep(.0,.55,land.g));
    float road=smoothstep(.08,.85,land.r);
    float night=1.-smoothstep(-.11,.04,frame.sun.y);
    float wet=weatherRain();
    float ao=clamp((128./255.-land.a)*2.,0.,1.);
    float brightness=clamp((land.a-128./255.)*2.,0.,1.);
    vec2 g=mercatorOffset(angle)*2.;
    float detail=0.;
    if(footprint<12.) {
        // Repeat at an integral divisor of the tile width. The surface stays
        // attached to the ground through camera motion and chart changes.
        vec2 st=fract(g)*512.;
        detail=(textureLod(rockMap,st/32.,clamp(log2(max(.05,footprint)*12.),0.,7.)).r-.5);
        detail*=1.-smoothstep(3.,12.,footprint);
    }
    float beam=sunTransmission(ray*dist)*valley.x;
    vec3 light=surfaceSky(h,ray.xz*dist)*valley.y*vec3(1.4,1.29,1.02)+beamLight(h*.001)*(max(beamDirection().y,0.)*beam);
    vec3 trees=vec3(.084,.129,.042)*(1.+detail*.58);
    vec3 lawns=mix(vec3(.14,.208,.068),trees,smoothstep(.61,.94,land.b));
    if (grass > 0. && frame.season.y > 0.)
        lawns = seasonalTurf(lawns, h, smoothstep(.61, .94, land.b));
    vec3 result=mix(color,lawns*light,.67*grass);
    vec3 asphalt=mix(vec3(.131,.138,.143),vec3(.057,.063,.071),wet)*(1.+detail*.4);
    vec3 streets=asphalt*light;
    float glaze=pow(1.-clamp(abs(ray.y),0.,1.),4.);
    streets+=surfaceSky(h,ray.xz*dist)*(.025+wet*(.15+.64*glaze));
    streets+=beamLight(0.)*beam*wet*pow(max(dot(reflect(ray,vec3(0.,1.,0.)),beamDirection()),0.),48.)*.62;
    result=mix(result,streets,road*.94);
    if(land.g<.6)
        result=pavement(result,g,land.b,ray,dx,dy,footprint,dist,light,wet,night,gloss);
    result*=1.-ao*.46;
    vec3 lamp=vec3(1.,.51,.18);
    result+=lamp*night*(brightness*(.055+.152*brightness)+road*.006);
    return mix(color,result,coverage);
}
// Project the disturbed ray into the planar reflection. A wave facing the
// eye samples higher on the skyline, hence lower in the mirrored image.
// Spread the residual footprint along that same axis as detail falls below
// a pixel. The mirror texture stores premultiplied colour and coverage.
vec3 vectorReflection(vec3 sky, vec3 ray, vec3 reflected, float waterHeight, float roughness,
                      float parallax, float weight, float pond) {
    if ((frame.site.w != 4. && frame.site.w != 1.) || frame.eye.y >= 2600. ||
        abs(waterHeight-atlas.reflection.x) > (atlas.reflection.y>0. ? .84 : 3.) || ray.y > 0.)
        return sky;
    vec2 center = (gl_FragCoord.xy - frame.sampleInfo.xy) / frame.viewport.xy;
    vec2 focal = .5 / vec2(frame.rightTan.w, frame.upTan.w);
    vec3 mirror = reflected * vec3(1., -1., 1.);
    float z = dot(mirror, frame.forwardTime.xyz);
    vec2 projection = vec2(dot(mirror, frame.rightTan.xyz), -dot(mirror, frame.upTan.xyz));
    vec2 mapped = .5 + projection * focal / max(.18, z);
    vec2 uv = mix(center, mapped, parallax);
    uv = .5 + (uv-.5) * frame.mirrorView.xy;
    uv.y += frame.mirrorView.z * .5;
    // The along-ray slope distribution rotates the reflected ray twice
    // as far as the facet normal. At a grazing angle the transverse lobe
    // is much narrower. Use an elongated, prefiltered footprint to avoid
    // sampling isolated points of the sky or individual lit windows.
    vec2 size = vec2(textureSize(sampler2D(waterMirror, bayLinear), 0));
    vec2 projectionScale = 2. * parallax * focal * frame.mirrorView.xy * roughness;
    float rise = clamp(.5 * (reflected.y-ray.y), 0., 1.);
    float major = projectionScale.y * size.y;
    float minor = projectionScale.x * size.x * max(.063, rise);
    float level = log2(max(1., max(.23 * major, .91 * minor)));
    vec2 majorAxis = vec2(-frame.rightTan.y, frame.upTan.y) * projectionScale;
    float span = clamp(1. - minor/max(.01,major), .18, 1.);
    vec4 hit = vec4(0.);
    for (int i = -2; i <= 2; i++) {
        vec2 st = uv + float(i) * majorAxis * (.60 * span);
        float edge = max(abs(st.x - .5), abs(st.y - .5));
        float kernel = i == 0 ? .38 : (abs(i) == 1 ? .245 : .065);
        hit += textureLod(sampler2D(waterMirror, bayLinear), st, level) *
               (kernel * (1. - smoothstep(.463, .5, edge)));
    }
    // The simplified mirror pass omits the cast shadows, glazing, and
    // cloud attenuation of the full facade shader. Preserve lit windows.
    float day = smoothstep(-.065, .12, frame.sun.y);
    float cover = frame.stream.w * smoothstep(.36, .91, frame.weather.x);
    // Reflected tree crowns already have a leaf and shadow model.
    // Keep their colour in the narrow lobe of a sheltered pond.
    float washout = mix(.39+.24*cover,.072+.12*cover,pond);
    vec3 daylight = mix(hit.rgb, vec3(dot(hit.rgb, vec3(.21, .72, .07))), washout);
    daylight *= mix(.56-.23*cover,.94-.17*cover,pond);
    // The filter dilutes subpixel emitters. Keep the boost away from
    // both dim sky radiance and already bright HDR sources.
    float value = dot(hit.rgb, vec3(.31, .58, .11));
    float lights = smoothstep(.0014, .014, value) * (1. - smoothstep(-.15, .01, frame.sun.y));
    // Preserve the intermittency of thin strips. Strong ripples pick up
    // bright points, but dark portions of the shoreline remain dark.
    float source = smoothstep(.005,.053,value);
    vec3 luminous = hit.rgb * (1. + lights * source * min(3.71,.35*inversesqrt(value+.003)));
    vec3 radiance = mix(luminous,daylight,day);
    float blend = weight * (1. - smoothstep(1200., 2600., frame.eye.y));
    return sky * (1. - hit.a * blend) + radiance * blend;
}
#endif
