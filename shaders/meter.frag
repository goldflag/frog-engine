#version 450
#include "color.glsl"
#include "sun_direction.glsl"
layout(binding = 4) uniform sampler2D radiance;
layout(binding = 6) uniform sampler2D halo;
layout(binding = 7) uniform sampler2D previousMeter;
layout(location = 0) out vec4 reading;

// Measure the resolved disk, including occlusion by land and cloud. A
// pixel average of the whole frame alone can miss the sun entirely.
float solarMeter() {
    vec3 sun = apparentSun(max(.0, frame.eye.y) * .001);
    float z = dot(sun,frame.forwardTime.xyz);
    if (z < .08)
        return 0.;
    vec2 scale = .5 / (z * vec2(frame.rightTan.w, frame.upTan.w));
    vec2 offset = vec2(dot(sun,frame.rightTan.xyz),-dot(sun,frame.upTan.xyz)) * scale;
    float edge = max(abs(offset.x),abs(offset.y));
    if (edge >= .5)
        return 0.;
    vec2 center = .5 + offset;
    vec2 stepUV = scale * .0024;
    vec3 energy = .40 * textureLod(radiance, center, 0.).rgb;
    for (int i = 0; i < 4; ++i) {
        vec2 p = center + stepUV * vec2((i&1)==0 ? -1. : 1.,(i&2)==0 ? -1. : 1.);
        energy += .15 * textureLod(radiance,p,0.).rgb;
    }
    return smoothstep(.60,2.6,log2(1.+dot(energy,photopic))) * (1.-smoothstep(.39,.5,edge));
}

void main() {
    float base = baseExposure();
    if (frame.metering.x > 0. || frame.eye.y > 90000.) {
        // Exposure lock bypasses adaptation only. Lens scatter still
        // depends on the disk actually being in the frame and visible.
        reading=vec4(base,0.,0.,solarMeter());
        return;
    }
    // Measure log luminance in a single, small draw. Discard extreme
    // influence from specular points, dark corners and the sun itself.
    vec2 sums = vec2(0.);
    float total=0.;
    for(int j=0; j<10; ++j) {
        for(int i=0; i<16; ++i) {
            vec2 uv=(vec2(i,j)+.5)/vec2(16.,10.);
            vec2 p=uv-.5;
            float weight=1.-1.23*dot(p,p);
            vec3 sampleLight=textureLod(halo,uv,0.).rgb;
            float value=clamp(dot(sampleLight,photopic)*base,.006,1.85);
            sums+=vec2(log2(value),value*value)*weight;
            total+=weight;
        }
    }
    float daylight=smoothstep(-.098,.15,frame.sun.y);
    float key=mix(.064,.226,daylight);
    float veil=cloudVeil()*(1.-.84*frame.wind.z)*(1.-smoothstep(.25,.98,frame.weather.w));
    key*=1.+.52*veil;
    float average=sums.x/total;
    float rms=sqrt(sums.y/total);
    float meter=(log2(key)-average)*.48;
    // Snowfields and bright cloud decks ought to stay bright. Retain
    // daylight contrast across them, with a small allowance for highlights.
    meter-=.34*smoothstep(.62,1.31,rms);
    // Leave enough headroom for the eye to resolve dim streets. A bright
    // facade or a sign filling the frame should still meter itself down.
    float maximum=mix(.82,1.27,daylight);
    meter=clamp(meter,-.21,maximum)*(1.-smoothstep(8000.,68000.,frame.eye.y));
    float civil=smoothstep(-.11,-.012,frame.sun.y)*(1.-smoothstep(.0,.225,frame.sun.y));
    float exposure=log2(base)+meter+(.32*veil+.24*civil)*(1.-smoothstep(2400.,10900.,frame.eye.y));
    float beam = solarMeter();
    float lowSun = 1. - smoothstep(.042,.285,frame.sun.y);
    float above = 1.-smoothstep(7000.,27000.,frame.eye.y);
    exposure -= (.23 + 1.57*lowSun) * beam * above;
    // History is invalid after a cut or a seek. Otherwise adapt faster to
    // a bright opening than to shade. The sample clock stops when paused.
    // Each frozen sample meters the running mean. Only the last reading
    // is developed, without the adaptation lag of a moving camera.
    if(frame.sampleInfo.z > 0. && frame.metering.z == 0.) {
        float last=log2(max(.001,texelFetch(previousMeter,ivec2(0),0).r));
        float seconds=max(1./240.,frame.metering.y);
        float speed=exposure<last?4.8:2.4;
        exposure=mix(last,exposure,1.-exp(-speed*seconds));
    }
    reading=vec4(exp2(exposure),average,rms,beam);
}
