#ifndef FROG_LOW_CLOUD_LIGHT
#define FROG_LOW_CLOUD_LIGHT

#include "beam_load.glsl"

void integrateLow(ivec2 px, vec3 ray, float eyeHeight, bool fast, out vec4 radiance, out vec4 distances) {
    radiance = distances = vec4(0.);
    float base = frame.scud.y, layer = frame.scud.z;
    vec2 chord = layerChordAt(eyeHeight, ray.y, 46000., vec2(base, base + layer));
    if (chord.y <= chord.x)
        return;
    CloudField field = cloudField();
    vec3 axis = field.eastUpSouth * ray;
    vec3 origin = field.eastUpSouth[1] * eyeHeight;
    vec3 sun = field.eastUpSouth * beamDirection();
    float mu = clamp(dot(ray,beamDirection()), -1., 1.);
    float lobe = .28 * phase(mu,.69) + .13 * phase(mu,-.29) + .26;
    float wet = weatherRain();
    float deck = smoothstep(.48, .91, frame.weather.x);
    vec3 direct = beamLight((base + .48*layer)*.001);
    vec3 sky = skyAt(frame.sun.y);
    vec3 ambient = mix(sky*vec3(1.45,1.2,.96),vec3(dot(sky,vec3(.31,.58,.11))),.59*deck);
    ambient += .23*cloudTwilight(ray,base + .5*layer);
    float stratus = deck * (1.-wet) * (1.-smoothstep(2400.,4600.,frame.weather.z));
    stratus *= smoothstep(-.04,.22,beamDirection().y);
    vec3 fill = (.29*ambient + .011*direct)*stratus;
    fill *= vec3(.81,1.,1.23);
    vec3 accum=vec3(0.);
    float underlight=0.;
    float trans=1., mean=0., front=0., back=0.;
    float nearest=max(0.,max(base-eyeHeight,eyeHeight-base-layer));
    WeatherMarch march=startMarch(chord,nearest,fast ? 82. : 29.,fast ? .143 : .052);
    float jitter = fast ? .5 : cloudStep(px,0xb5297a4du);
    float curve = (1.-ray.y*ray.y)*(.5*frame.world.y);
    for(int i=0; i<(fast ? 34 : 89); ++i) {
        vec2 interval=nextInterval(march,chord);
        float width=max(.0,interval.y-interval.x);
        float t=interval.x+width*jitter;
        float h=(eyeHeight-base+t*(ray.y+t*curve))/layer;
        vec3 delta=origin+axis*t;
        float detail=fast ? .0 : 1.-smoothstep(2400.,11200.,t);
        float rho=scudDensity(field,delta,h,detail);
        if (rho > .001) {
            float alpha=1.-exp(-rho * min(360.,width) * (.013*frame.scud.w));
            float beam=beamDirection().y > -.07 ? skyColumn(ray*t+vec3(0.,eyeHeight,0.)).y : 0.;
            float up = smoothstep(.09,.78,h);
            float thickness = rho*.79;
            if (beam > .015 && !fast) {
                float rise = max(.0,beamDirection().y)/layer;
                float probe = min(163.,(1.-h)/max(.0002,rise));
                thickness += .62*scudDensity(field,delta+sun*(probe*.32), h+probe*.32*rise,.58) +
                             1.33*scudDensity(field,delta+sun*probe,h+probe*rise,.0);
            }
            float light = .25 + .38*up + .21*(1.-rho);
            light *= 1.-.45*wet;
            vec3 multiple = ambient * light + direct * (.056+.07*up)*(1.-.87*deck);
            vec3 first = direct * beam * lobe * exp(-thickness*frame.scud.w);
            float weight=alpha*trans;
            vec3 flash=lightningSource(ray*t+vec3(0.,eyeHeight,0.),rho);
            accum += (multiple+first+fill*(1.-.41*rho)+flash)*weight;
            underlight += weight * (.51+.69*(1.-rho)) * (1.-.42*up);
            mean += t*weight;
            if (trans > .98) front=interval.x;
            if (trans > .12) back=interval.y;
            trans-=weight;
            if(trans<.012)break;
        }
        if(interval.y >= chord.y)break;
    }
    if(trans>.99998)return;
    mean/=1.-trans;
    float mid=max(.0,.001*eyeHeight+.0005*mean*(ray.y+.5*curve*mean));
    vec2 column=.001*mean*exp(-mid*invScale);
    vec3 glow=cloudGlow(ray,mean,eyeHeight+mean*(ray.y+curve*mean),base);
    vec3 color=(accum+glow*underlight)/(1.-trans);
    vec3 aerial=airAt(color,ray,column,mid,frame.sun.y);
    float opacity=(1.-trans)*(1.-smoothstep(21200.,46000.,mean));
    radiance=vec4(aerial*opacity,opacity);
    distances=vec4(min(front,mean),mean,max(back,mean),0.)*(.001*opacity);
}
#endif
