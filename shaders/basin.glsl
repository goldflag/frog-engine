#ifndef FROG_BASIN
#define FROG_BASIN

// An inland surface sees wind from the last open stretch upwind.
// Use increasingly broad footprints so a narrow spit can interrupt the
// short fetch without also painting a sharp streak through the lake.
float lakeWind(vec2 angle, vec2 chart, float city, vec2 direction, vec3 p, vec3 flow, mat3 axes) {
    vec2 stepAngle = direction * vec2(1./max(.08,frame.globe.x),1.) * frame.world.y;
    float reach = 0., line = 1.;
    float dist = 11.;
    for (int i=0;i<4;++i) {
        float wet;
        if (city > .5) {
            vec2 uv = (chart - direction*dist)/baySpan + .5;
            float level=log2(max(1.,dist*1100./baySpan));
            wet=textureLod(sampler2D(groundMask,bayLinear),uv,level).r;
        } else {
            float valid;
            float value = vectorGround(angle-stepAngle*dist,dist*.30,valid).g;
            wet=mix(.64,value,smoothstep(.01,.76,valid));
        }
        line *= .18+.82*smoothstep(.04,.96,wet);
        reach += line*.25;
        dist*=3.;
    }
    // Light air makes flecks of rippled water. Larger bands of wind
    // sweep through the longer reaches. Keep the wind shadow at the bank.
    vec3 breeze=capillary(p-.48*flow,axes,512.,3.1);
    vec3 curl=capillary(p-.29*flow,axes,128.,.64);
    float gust=.71*breeze.z+.40*curl.z;
    float open=.24+.76*reach;
    return min(1.32,open*(.30+1.06*smoothstep(-.31,.37,gust+.22*(reach-.45))));
}
// EOX colour is display-referred, with an unknown fraction of sky
// reflection. Use the median hue and intensity as evidence for a water
// type instead of treating the mosaic as bottom reflectance.
vec3 lakeTint(uint sampleRGB,float extent){
    vec3 water = vec3(.065,.082,.031);
    if ((sampleRGB & 0xffffffu)==0u) return water;
    vec3 rgb=vec3((uvec3(sampleRGB)>>uvec3(0,8,16))&255u);
    float cool=smoothstep(.0,14.,rgb.b-rgb.g);
    float rich=smoothstep(2.,19.,rgb.g-rgb.b)*smoothstep(33.,73.,rgb.g);
    float mineral=smoothstep(-13.,21.,rgb.r-rgb.g);
    float strength=smoothstep(28.,103.,rgb.g);
    vec3 green=vec3(.081,.119,.023);
    vec3 stain=mix(vec3(.066,.055,.028),vec3(.016,.039,.032),extent);
    vec3 lake=mix(stain,green,rich);
    lake=mix(lake,vec3(.008,.029,.049),cool);
    lake=mix(lake,vec3(.119,.091,.051),mineral);
    return lake*(.89+.62*strength);
}
// Pollen, seeds and a few leaves gather at the smooth end of wind
// streaks. The cell count divides a Mercator tile exactly. Width and the
// oblique footprint jointly control the projected area of each fleck.
vec4 lakeFlotsam(vec2 angle, vec2 travel, float grazing, float width, float exposure,
                 float heightM, float extent){
    float pitch=mapPitch()*.125;
    vec2 q=mercatorOffset(angle)*8192.-travel*(.007/pitch);
    vec2 location=mod(floor(q),8192.);
    float id=hash12(location);
    float bloom=.43;
    float autumn=.0;
    if(frame.season.y>.0) {
        GrowingSeason g=growingSeason(heightM,angle);
        bloom=.21+.57*exp(-pow(abs(g.day-g.bud-25.)/29.,2.));
        autumn=g.deciduous*exp(-pow(abs(g.day-g.peak-6.)/27.,2.));
    }
    float density=(bloom+.8*autumn)*(1.-.83*extent)*(1.-.63*smoothstep(.26,1.,exposure));
    if(id>density)return vec4(0.);
    vec2 pos=vec2(hash12(location+77.),hash12(location.yx+301.));
    vec2 v=(fract(q)-.232-.536*pos)*pitch;
    float heading=6.283*hash12(location+71.);
    vec2 u=vec2(cos(heading),sin(heading));
    float size=hash12(location+39.);
    bool leaf=size>.944-.24*autumn;
    float blur=width*inversesqrt(max(.19,grazing));
    float r=leaf?.024+.017*pos.x:.003+.007*size;
    vec2 leafUV=vec2(dot(u,v),dot(vec2(u.y,-u.x),v));
    float d=leaf ? length(vec2(.67,1.64)*leafUV) : length(v);
    float mask=(1.-smoothstep(max(.0,r-blur),r+blur,d))*min(1.,r*r/max(.000001,blur*blur));
    vec3 pigment=mix(vec3(.53,.434,.237),vec3(.84,.817,.711),pos.y);
    if(leaf){
        pigment=mix(vec3(.153,.128,.036),vec3(.588,.21,.023),pos.y);
        pigment*=1.-.66*smoothstep(-.001,.002,leafUV.y);
        pigment+=vec3(.17,.124,.026)*(1.-smoothstep(.001,.002,abs(leafUV.y)));
    }
    float fade=(1.-smoothstep(.046,.082,width))*(.5+.5*smoothstep(.0,.11,density-id));
    return vec4(pigment,mask*fade);
}
#endif
