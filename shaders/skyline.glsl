#ifndef FROG_SKYLINE
#define FROG_SKYLINE
#include "city_surface.glsl"

// Trace above a local datum so a street on a hillside is a receiver too.
// The footprint mask also covers the city behind the camera. A short ray
// plus a final bisection keeps this practical for close glass and puddles.
vec3 reflectedBlock(vec3 environment, vec2 mt, float aboveFloor, vec3 ray, float footprint, float strength) {
    float pitch = mapPitch();
    vec2 stepMT=ray.xz/(512.*pitch);
    float t=1.35*pitch+.25, prev=0.;
    for (int i=0;i<12;i++) {
        float y=aboveFloor+ray.y*t;
        if(y<0. || y>724.)break;
        uint hit=cityRoof(mt+stepMT*t);
        float roof=float(hit>>5u)*.5;
        if(roof>y) {
            for (int j=0;j<3;j++){
                float m=.5*(t+prev);
                uint probe=cityRoof(mt+stepMT*m);
                if(.5*float(probe>>5u)>aboveFloor+ray.y*m) {
                    t=m;
                    hit=probe;
                } else prev=m;
            }
            roof=float(hit>>5u)*.5;
            float signature=float(hit&31u);
            float tint=fract(.618*signature);
            vec2 cell=vec2(dot(fract(mt+stepMT*t)*512.,vec2(pitch*.33)),(aboveFloor+ray.y*t)*.273);
            vec2 tile=floor(cell);
            float paneLight=hash12(tile+signature);
            vec2 panel=abs(fract(cell)-.5);
            float px=min(.45,.02+.23*footprint+.0014*t);
            vec2 side=1.-smoothstep(vec2(.38,.36)-px,vec2(.38,.36)+px,panel);
            float pane=side.x*side.y;
            float daylight=smoothstep(-.15,.25,frame.sun.y);
            vec3 stone=mix(vec3(.078,.077,.071),vec3(.363,.304,.26),tint);
            vec3 glassColor=vec3(.028,.060,.09)*(.54+.91*paneLight);
            vec3 surface=mix(stone,glassColor,pane);
            vec3 ambient=skylight()*1.16;
            float sunlit=smoothstep(.22,.85,tint+.2*ray.y)*max(.0,dot(-ray.xz,beamDirection().xz));
            float skyView=smoothstep(.0,roof,aboveFloor+ray.y*t);
            vec3 reflected=surface*(ambient+beamLight(0.)*sunlit)*(.39+.61*skyView);
            reflected+=pane*(1.-daylight)*vec3(.19,.121,.064)*step(.874,paneLight);
            reflected+=pane*daylight*skyView*vec3(.02,.026,.032);
            return mix(environment,reflected,strength*(1.-smoothstep(132.,320.,t)));
        }
        prev=t;
        t=t*1.39+1.65;
    }
    return environment;
}
#endif
