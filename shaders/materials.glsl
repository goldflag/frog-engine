#ifndef FROG_MATERIALS
#define FROG_MATERIALS
#include "repeat.glsl"
layout(set=0,binding=37) uniform texture2DArray scans;
const int asphaltScan=0, concreteScan=1, brickScan=2, stoneScan=3, fellScan=4, graniteScan=5, forestScan=6, grassScan=7;
const int sandScan=8, shingleScan=9, plasterScan=10, formworkScan=11;
const int cobbleScan=12, paversScan=13, clayScan=14, slateScan=15;
bool hasDetailScans() {
    return textureSize(sampler2DArray(scans,repeatLinear),0).z >= 32;
}
struct SurfaceScan {
    vec3 color;
    vec2 slope;
    float rough;
};
bool hasScans(){
    return textureSize(sampler2DArray(scans,repeatLinear),0).x>1;
}

// Normalize away the average material colour. This keeps each region's
// observed palette and its weather response while retaining grain, mortar,
// dirt and local changes in reflectance captured in the surface scan.
SurfaceScan detailScan(int material,vec2 st,float footprint) {
    // Keep the means in registers on drivers that materialize
    // dynamically indexed arrays in per-fragment scratch.
    vec3 mean;
    if (material < fellScan)
        mean = material < brickScan ? (material == asphaltScan ? vec3(.064,.042,.029) : vec3(.244,.203,.163))
                                    : (material == brickScan ? vec3(.389,.306,.208) : vec3(.562,.378,.218));
    else if (material < sandScan)
        mean = material < forestScan ? (material == fellScan ? vec3(.136,.090,.031) : vec3(.165,.158,.103))
                                     : (material == forestScan ? vec3(.292,.249,.120) : vec3(.082,.049,.009));
    else if (material < cobbleScan)
        mean = material < plasterScan ? (material == sandScan ? vec3(.121,.095,.066) : vec3(.291,.161,.076))
                                      : (material == plasterScan ? vec3(.407,.366,.351) : vec3(.290,.273,.242));
    else
        mean = material < clayScan ? (material == cobbleScan ? vec3(.151,.126,.099) : vec3(.248,.207,.158))
                                   : (material == clayScan ? vec3(.311,.086,.027) : vec3(.295,.252,.192));
    float lod=clamp(log2(max(.001,footprint)*888.),0.,8.);
    vec4 data=textureLod(sampler2DArray(scans,repeatLinear),vec3(st,float(2*material)),lod);
    vec3 s=data.rgb;
    vec3 linear=s*(s*(s*.305306011+.682171111)+.012522878);
    vec3 ratio=linear/mean;
    ratio=clamp(ratio,.21,2.7);
    float light=dot(ratio,vec3(.24,.64,.12));
    vec3 normal=textureLod(sampler2DArray(scans,repeatLinear),vec3(st,float(2*material+1)),lod).xyz*2.-1.;
    return SurfaceScan(mix(vec3(light),ratio,.44),normal.xy,data.a);
}

void landScan(inout vec3 albedo,inout vec3 normal,vec2 metres,float height,float footprint,float exposed) {
    if(!hasScans() || footprint>=6. || exposed<=.01)return;
    // Two rock scales. Project along the dominant wall axis to avoid
    // stretching the terrestrial imagery over a vertical cliff.
    vec2 wall=vec2(abs(normal.x)>abs(normal.z)?metres.y:metres.x,-height);
    float cliff=1.-smoothstep(.26,.68,normal.y);
    vec2 at=mix(metres,wall,step(.53,cliff));
    float w=exposed*(1.-smoothstep(.86,6.,footprint));
    SurfaceScan broad=detailScan(fellScan,at/78.,footprint/78.);
    vec3 pigment=broad.color;
    vec2 slope=.5*broad.slope;
    if(footprint<.44) {
        float fineWeight=1.-smoothstep(.085,.44,footprint);
        SurfaceScan fine=detailScan(graniteScan,at/3.,footprint/3.);
        pigment*=mix(vec3(1.),fine.color,.66*fineWeight);
        slope+=fine.slope*fineWeight;
    }
    vec3 lateral=abs(normal.x)>abs(normal.z)?vec3(0.,slope.y,slope.x):vec3(slope.x,slope.y,0.);
    normal=normalize(normal+w*mix(vec3(slope.x,0.,-slope.y),lateral,cliff)*.73);
    albedo*=mix(vec3(1.),pigment,.48*w);
}
vec3 fieldScan(vec3 color,vec2 mt,float wood,float coverage,float footprint) {
    if(!hasScans() || footprint>=.29 || coverage<=.01)return color;
    vec2 p=mt*2048.;
    float w=coverage*(1.-smoothstep(.033,.29,footprint));
    SurfaceScan s=detailScan(wood>.57?forestScan:grassScan,p,footprint*.5);
    float micro=clamp(1.+dot(s.slope,frame.sun.xz)*.38,.63,1.24);
    return color*mix(vec3(1.),s.color*micro,.59*w);
}
#endif
