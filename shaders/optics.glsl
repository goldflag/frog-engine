#ifndef FROG_OPTICS
#define FROG_OPTICS
#include "geography.glsl"
layout(set = 0, binding = 11) uniform sampler2D rockMap;

#include "sun_direction.glsl"
#include "repeat.glsl"
layout(binding = 48) uniform texture2DArray airTables;

// Blend two clear-air profiles. The compact layer in weather.glsl adds
// local rain and fog extinction separately. At high altitude the choice
// should have no effect on light reflected by the other side of Earth.
float humidFraction() {
    // Cloud fraction describes a layer above the observer. A solid deck
    // can still have excellent horizontal visibility in the air below it.
    float damp = smoothstep(.006,.17,frame.weather.w);
    float haze = .135 + .125*smoothstep(.0,.76,frame.weather.x) + .555*damp;
    float visible=frame.stream.w*(1.-smoothstep(12000.,44000.,frame.eye.y));
    return mix(.18,haze,visible);
}
float aerosolLoss() {
    return mix(clearAerosol,humidAerosol,humidFraction());
}
vec3 atmosphereAt(float h,float mu,int layer) {
    vec2 size=vec2(textureSize(sampler2DArray(airTables,repeatLinear),0).xy);
    vec2 uv=airCoordinates(h,mu,layer,size);
    vec3 dry=textureLod(sampler2DArray(airTables,repeatLinear),vec3(uv,float(layer)),0.).rgb;
    vec3 wet=textureLod(sampler2DArray(airTables,repeatLinear),vec3(uv,float(layer+3)),0.).rgb;
    return mix(dry,wet,humidFraction()) * frame.celestial.y;
}
vec3 extinction(vec2 column) {
    return column.x * rayleigh + column.y * aerosolLoss();
}
vec3 sunlightAt(float h,float mu) {
    h=clamp(h,.0,skyCeiling);
    mu=refracted(h,mu);
    return atmosphereAt(h,mu,0)*dayDisk(h,mu);
}
// Reuse the atmospheric tables for the Moon. The night camera is
// balanced a little cooler than the reflected solar spectrum.
vec3 lunarFlux() {
    return vec3(.60,.76,.91) * frame.celestial.z;
}
vec3 beamLightAt(float h, float mu) {
    vec3 energy = sunlightAt(h,mu);
    return frame.celestial.z > 0. ? energy*lunarFlux() : energy;
}
vec3 beamLight(float h) {
    return beamLightAt(h,beamDirection().y);
}
vec3 skyAt(float mu) {
    vec3 sky=atmosphereAt(.0,mu,2);
    float civil=smoothstep(-.19,-.047,mu)*(1.-smoothstep(.0,.24,mu));
    // Diffuse reflection from the surroundings and a dark-adapted floor
    // for the current camera when the daylight integral tends to zero.
    sky+=civil*vec3(.018,.029,.056) + vec3(.0014,.0027,.0059);
    if (frame.celestial.z > 0. && mu < .0)
        sky += atmosphereAt(.0,frame.moon.y,2) * lunarFlux();
    return sky*vec3(1.29,1.25,1.16);
}
vec3 skylight() {
    return skyAt(frame.sun.y);
}
vec2 phaseFunctions(vec3 ray) {
    return airPhase(dot(ray,frame.sun.xyz));
}
// Sample the real night-light footprint in the same Earth frame as the
// day images. The air over a distant town lights the horizon even if
// there are no buildings loaded at that position.
float urbanEmission(vec3 ray, float rangeM, float lod) {
    vec3 n=normalize(vec3(0.,1.,0.) + ray * (rangeM * frame.world.y));
    float lights=textureLod(earthPhoto,globalUV(n),lod).a;
    return lights*lights;
}
vec3 groundBounceAt(vec3 ray, float solar, float eyeHeight) {
    if (solar >= .014 || eyeHeight >= 17000.)
        return vec3(0.);
    float far = urbanEmission(ray,16400.,1.21);
    float local = urbanEmission(ray,4000.,.26);
    float weight = .52 + .39*smoothstep(.0,.34,ray.y);
    float emission = mix(far,local,weight);
    float sky = exp(-max(.0,ray.y)*1.78 - max(0.,eyeHeight)*.00032);
    float dusk = 1.-smoothstep(-.169,.014,solar);
    vec3 city = mix(vec3(.056,.038,.024),vec3(.060,.050,.044),weight);
    return city * (emission * sky * dusk);
}
// Indirect light reaches the lower atmosphere after the disc has set.
// Reference the solar arc and Earth's rising shadow to the depressed
// horizon. The warm lobe fades before the much broader blue twilight.
vec3 twilightAirAt(vec3 ray, float sunAngle, float eyeHeight) {
    float dip = sqrt(max(0.,2.*eyeHeight*frame.world.y));
    float solar = sunAngle + min(.044,.73*dip);
    float civil = smoothstep(-.229,-.041,solar) * (1. - smoothstep(.015,.210,solar));
    if (civil<=0.)
        return vec3(0.);
    float elevation = ray.y + dip;
    float toward = clamp(.5+.5*dot(ray,frame.sun.xyz),0.,1.);
    float away = 1.-smoothstep(.10,.65,toward);
    float depression = max(0.,-solar);
    float shadow = smoothstep(-.012,.071,elevation - .76*depression);
    float limb = smoothstep(-.14,-.015,solar);
    float broad = exp(-4.1*max(0.,elevation));
    vec3 sky = mix(vec3(.041,.065,.127),vec3(.078,.099,.154),limb);
    sky *= (.16 + .84*broad)*(1.-.78*away*(1.-shadow));
    // The pink antisolar arc sits just above the blue shadow. On the
    // other side of the sky, the last grazing paths through illuminated
    // air turn from amber through vermilion as the sun sinks.
    float rim = (elevation - .081 - .62*depression) / .064;
    float pink = exp(-.5*rim*rim)*smoothstep(.003,.065,elevation-.57*depression);
    pink *= away*limb*(1.-smoothstep(.016,.107,solar));
    float band = elevation - .048 - .26*depression;
    float edge = sqrt(band*band+.00034);
    float glow = exp(-edge*10.) + .48*exp(-edge*27.);
    float reach = smoothstep(-.156,-.028,solar);
    float azimuth = toward*toward*toward*toward;
    float ember = 1.-smoothstep(-.084,.081,solar);
    vec3 warm = mix(vec3(.51,.190,.032),vec3(.348,.042,.008),ember);
    vec3 gold = warm * (reach*glow*azimuth*(.21+.79*azimuth));
    float dust = exp(-6.1*edge) * azimuth * reach;
    sky *= exp(-dust*vec3(.19,1.14,1.75));
    vec3 arc = vec3(.214,.064,.023)*pink;
    return civil * (sky+gold+arc) * (1.-smoothstep(8300.,37000.,eyeHeight));
}
vec3 airAt(vec3 surface, vec3 ray, vec2 column, float scatterHeight, float sunAngle) {
    vec3 optical = extinction(column);
    vec3 trans = exp(-optical);
    vec2 lobes = phaseFunctions(ray);
    vec3 molecular = rayleigh * column.x / max(optical, vec3(1e-6));
    vec3 phase = mix(vec3(lobes.y*albedoMie), vec3(lobes.x), molecular);
    float below = 1. - smoothstep(frame.weather.y,frame.weather.y+max(frame.weather.z,1.),1000.*scatterHeight);
    float deck = frame.stream.w * below * smoothstep(.45,.91,frame.weather.x);
    vec3 order = atmosphereAt(scatterHeight,sunAngle,1);
    vec3 direct = phase * sunlightAt(scatterHeight,sunAngle);
    if (frame.celestial.z > 0.) {
        vec2 moon = airPhase(dot(ray,frame.moon.xyz));
        vec3 lunar = mix(vec3(moon.y*albedoMie),vec3(moon.x),molecular);
        direct += lunar * beamLight(scatterHeight);
        order += lunarFlux() * atmosphereAt(scatterHeight,frame.moon.y,1);
    }
    // A dry stratiform layer shades both single and multiple scattering
    // in the air below. Use a hemispheric source with a shorter blue tail.
    float wet = frame.stream.w * frame.wind.z;
    vec3 shade = (.40+.39*wet)*order + vec3(.043,.046,.049)*(1.+.89*wet)*smoothstep(-.12,.25,sunAngle);
    vec3 diffuse = mix(direct+order,shade,deck);
    vec3 radiance = diffuse + groundBounceAt(ray,sunAngle,frame.eye.y) + twilightAirAt(ray,sunAngle,frame.eye.y);
    return surface * trans + radiance * (1.0 - trans);
}

#endif
