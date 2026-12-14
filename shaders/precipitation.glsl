#ifndef FROG_PRECIPITATION
#define FROG_PRECIPITATION

// Particle streaks are drawn in the depth buffer's coordinate system after
// opaque geometry. This file handles the light inside the storm and the
// fraction of snow retained by the different types of surfaces.
float snowfall(){
    return frame.stream.w*frame.advection.z;
}
// The narrow return strokes are depth-tested geometry. These broad lobes
// represent light inside the cloud and its halo in the intervening rain.
vec3 precipitation(vec3 light,vec3 ray,float limit,float contact) {
    vec4 event=frame.lightning;
    if (event.w<=.0)
        return light;
    float distanceM=max(1.,length(event.xz));
    float close=exp(-.00012*distanceM);
    float haze=1.-exp(-.00046*limit);
    float nearGlow=0., farGlow=0.;
    float nearest=min(limit,contact);
    for (int i=0; i<4; ++i) {
        vec3 point=frame.flashCenters[i].xyz-vec3(0.,frame.eye.y,0.);
        float along=clamp(dot(ray,point),0.,limit);
        float projected=length(point-along*ray);
        float surface=length(point-min(along,nearest)*ray);
        float width=94.+float(i)*89.;
        float energy= i==0 ? .18 : i==1 ? .91 : i==2 ? 1. : .52;
        nearGlow+=energy*exp(-projected/width-surface*.001);
        farGlow+=energy*exp(-projected*.00123-surface*.00095);
    }
    // Cloud contact changes rapidly around an illuminated bank. The
    // light leaking around that edge is warmer along wet paths.
    float cover=1.-smoothstep(410.,1470.,abs(nearest-distanceM));
    vec3 tint=mix(vec3(.69,.52,.94),vec3(1.,.58,.47),.13+.68*cover);
    float low=1.-smoothstep(frame.weather.y+200.,frame.weather.y+4800.,frame.eye.y);
    float strength=event.w*close*low;
    float glow=nearGlow*.26 + farGlow*(.038+.053*cover);
    vec3 scattering=tint*(strength*glow*haze);
    return light*(1.+.24*strength)+strength*.004*tint+scattering;
}

// Blades and near vegetation have no intervening cloud.
vec3 precipitation(vec3 light,vec3 ray,float limit) {
    return precipitation(light,ray,limit,limit);
}

vec3 freshSnow(vec3 base,vec2 tile,float footprint,float slope,float road,float lit,float height) {
    float amount=snowfall();
    if(amount<=0.)return base;
    float sampleWidth=max(.001,footprint);
    float fine=1.-smoothstep(.2,1.1,footprint);
    float macro=textureLod(rockMap,tile*32.,max(0.,log2(sampleWidth*4.))).r-.5;
    vec3 grains=textureLod(rockMap,tile*1024.,max(0.,log2(sampleWidth*126.))).rgb-.5;
    // Exposed slopes and regularly cleared roads retain considerably less snow.
    float keep=smoothstep(.42,.85,slope+.40*macro);
    float deposit=clamp(1.34*amount+.61*macro+.15*grains.x,0.,.945)*smoothstep(.0,.24,amount);
    float cover=keep*deposit*(1.-.71*road);
    float sun=max(.0,beamDirection().y)*lit;
    vec3 bright=skylight()*vec3(1.38,1.19,1.02)+beamLight(height*.001)*sun;
    vec3 snow=bright*vec3(.79,.86,.93)*(1.+.08*macro+.47*fine*grains.z);
    return mix(base,snow,cover);
}
#endif
