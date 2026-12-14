#ifndef FROG_NIGHT_GROUND
#define FROG_NIGHT_GROUND
#include "night_radiance.glsl"

// The city and surrounding region are two independent working sets. Use
// the same edge interpolation as the terrain so no rectangle lights up
// abruptly when crossing a river or approaching the limits of coverage.
vec3 lightNetwork(vec2 mt, float pixel) {
    vec3 result=vec3(0.);
    float left=1.;
    for (int i=0;i<2;++i) {
        int z=i==0 ? 12 : 10;
        PageSample page;
        if (!lookupPage(mt,z,12.,true,page))
            continue;
        float pitch = .5*page.scale;
        float lod = clamp(log2(max(1.,.80*pixel/max(.001,pitch))),.0,5.);
        float border=exp2(ceil(lod)) * (.5/512.);
        vec2 uv=clamp(page.uv.xy,vec2(border),vec2(1.-border));
        vec2 map=textureLod(sampler2DArray(roadLights,repeatLinear),vec3(uv,page.uv.z),lod).rg;
        float nearFade=i==0 ? 1.-smoothstep(16100.,30000.,frame.eye.y) :
                               1.-smoothstep(52000.,85300.,frame.eye.y);
        float weight=page.weight * nearFade;
        result+=vec3(map,1.) * (left*weight);
        left*=1.-weight;
        if(left<.001)break;
    }
    return result;
}

// Point density varies at block and district scale. Sub-pixel light
// sources fade into their integrated energy as the footprint expands.
// The origin is reduced before evaluating the jitter to keep the pattern
// stable at a camera rebase and at the antimeridian.
float pointsOfLight(vec2 p, float pixel) {
    vec2 cell=mod(floor(p),4096.);
    vec2 at=vec2(hash12(cell+11.),hash12(cell.yx+37.));
    vec2 d=fract(p) - (.175 + .65*at);
    float level=hash12(cell+63.);
    float power=.05+.95*smoothstep(.39,.95,level);
    float blur=max(.0,pixel-.10);
    float area=.015+.28*blur*blur;
    float lamp=power*(.023/area)*exp(-dot(d,d)/area);
    return mix(lamp,.026,smoothstep(.23,.79,pixel));
}

vec3 nightGlow(float value, float sun, vec2 angle, float distanceM, vec3 photo) {
    if (sun >= .04) return vec3(.0);
    float dusk=1.-smoothstep(-.20,.04,sun);
    float energy=value*value*(.22+.78*value);
    vec3 global=vec3(1.,.54,.18)*energy*.78;
    if (frame.eye.y >= 87000.) return global*dusk;

    float polar=poleFade(angle);
    float pixel=distanceM*2.*frame.upTan.w/frame.viewport.y;
    energy = localRadiance(energy,angle,pixel);
    if (energy<.0001 && value<.005) return vec3(0.);
    vec2 mt=mercatorOffset(angle);
    vec3 field=lightNetwork(mt,pixel)*polar;
    vec2 map=field.xy/max(.001,field.z);
    float road=map.x;
    float area=map.y;
    float vegetation=max(.0,photo.g-photo.r);
    float substrate=dot(photo,vec3(.42,.43,.15));
    float settlement=smoothstep(.026,.134,substrate-.7*vegetation);
    float block=smoothstep(.21,.79,area);
    float land=smoothstep(.025,.23,area);
    float dark=1.-smoothstep(.001,.029,vegetation);
    float mass=mix(.14+.86*settlement,.17+.81*block+.26*settlement,field.z);
    mass*=mix(.26+.74*dark,land,field.z);
    float zoom=128.;
    float pitch=4886.*max(.025,frame.globe.x)/zoom;
    vec2 p=mod(frame.mercator.xy,128.)*zoom + mt*zoom;
    float footprint=pixel/pitch;
    // A varying mix of low sodium lamps and white shop or office
    // light. The rings and radial routes set the street orientation,
    // and the smaller, irregular sources break up the thin lines.
    float lamp=pointsOfLight(p,footprint);
    vec2 rotated=mat2(1.5,1.,-1.,1.5)*p+16.5;
    float small=pointsOfLight(rotated,1.80*footprint);
    vec2 district=mod(p*.03125,512.);
    float activity=lattice(district).x;
    float districtTint=lattice(mod(p*.125,2048.)+20.).x;
    float live=clamp(.78+1.08*activity+.96*districtTint,.12,1.71);
    float shops=smoothstep(.58,.89,area)*field.z;
    float major=smoothstep(.28,.81,road);
    float white=clamp(.36+.34*shops+.57*districtTint+.47*activity,.025,.971);
    vec3 amber=vec3(1.,.394,.084);
    vec3 led=vec3(.76,.85,1.);
    vec3 domestic=mix(amber,led,white);
    vec3 traffic=mix(vec3(1.,.245,.039),vec3(1.,.601,.241),.29+.71*major);
    float scatter=.27*lamp+.58*small;
    float buildings=live*mass*(.0013+.52*scatter);
    // Higher wattage sources stand out over a bed of dim streets.
    // A dark block follows the canopy or park boundaries in the map.
    vec3 pools=domestic*buildings + (shops*.37*lamp)*led;
    vec3 lanes=traffic*road*(.005+.039*road+2.03*lamp)*(.37+.59*live);
    lanes+=led*road*(.74+.71*major)*small;
    vec3 lights=(pools+lanes*field.z)*energy;
    lights+=domestic*mass*(1.-field.z)*energy*(.001+.43*lamp)*live;
    return mix(lights,global,smoothstep(34000.,87000.,frame.eye.y))*dusk;
}
#endif
