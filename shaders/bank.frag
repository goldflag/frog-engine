#version 450
#extension GL_GOOGLE_include_directive : require
#include "atmosphere.glsl"
#include "light.glsl"
#include "materials.glsl"
#include "bank_mask.glsl"
#include "phenology.glsl"
layout(location=0) out vec4 color;

void main(){
    vec3 edge=cross(dFdx(local),dFdy(local));
    vec4 mask=bankMask();
    vec3 rel=relativePoint(point);
    float dist=max(.01,length(rel));
    vec3 ray=rel/dist;
    float height=point.y-variation.x;
    float wet=weatherRain();
    vec3 n=vec3(0.,1.,0.);
    vec3 paint;
    float ao=.91;
    float through=0.;
    float gloss=.0;
    if(traits.x==0.){
        vec3 facet=normalize(edge);
        if(dot(facet,ray)>0.)facet=-facet;
        n=normalize(facet+.45*normalize(local));
        float film=1.-smoothstep(.012,.236,height);
        float tint=traits.z;
        paint=mix(vec3(.054,.048,.037),vec3(.165,.148,.112),tint);
        if(hasScans()){
            vec2 st=abs(n.y)>.54?local.xz:vec2(abs(n.x)>abs(n.z)?local.z:local.x,-local.y);
            float pixel=dist*frame.upTan.w*2./frame.viewport.y;
            SurfaceScan detail=detailScan(graniteScan,st*.78+vec2(traits.y,traits.z),pixel*.78);
            paint*=mix(vec3(1.),detail.color,.65);
            n=normalize(n+.60*vec3(detail.slope.x,0.,detail.slope.y));
            float moss=smoothstep(.76,1.64,detail.color.g*traits.w+.29*n.y);
            paint=mix(paint,vec3(.055,.071,.026)*detail.color,moss);
        }
        float water=max(film,wet);
        paint*=1.-.59*water;
        gloss=.024+.29*water;
        ao=.52+.48*smoothstep(.0,.26,height);
    }else{
        float seed=variation.y;
        float tip=texcoord.y;
        // Restore the orientation of overlapping leaves from the
        // twig atlas, including the fold along each blade of a reed.
        vec3 relief=vec3(variation.z*mask.z,mask.w,variation.w*mask.z);
        n=normalize(vec3(local.x,.21+.61*tip,local.z)-.43*ray+1.47*relief);
        vec3 green=mix(vec3(.025,.052,.033),vec3(.116,.144,.042),traits.z);
        bool shrub=traits.x==2.;
        float dry=smoothstep(.79,.99,seed+.055*(1.-traits.w))*(shrub?.07:.73);
        if(frame.season.y>0.){
            GrowingSeason phase=growingSeason(point.y,(point.xz-frame.site.xy)/vec2(frame.site.z,6371000.));
            float brown=1.-smoothstep(phase.bud-18.,phase.bud+8.,phase.day)
                        +smoothstep(phase.peak-18.,phase.peak+11.,phase.day);
            dry=max(dry,brown*phase.deciduous*(shrub?.37+.54*traits.z:1.));
        }
        float light=clamp(mask.x,0.,1.);
        paint=mix(green,vec3(.232,.158,.071),dry);
        paint*=mix(.36,1.61,light*light)*(.79+.33*tip);
        paint=mix(paint,vec3(.102,.064,.043),mask.y);
        paint*=1.-.21*wet;
        ao=.39+.57*smoothstep(.0,.80,tip);
        float back=max(.0,-dot(n,beamDirection()));
        through=.087+back*(.32+.87*pow(max(.0,dot(ray,beamDirection())),4.));
        gloss=.024+.094*wet;
    }
    float snow=snowfall()*smoothstep(.44,.73,n.y);
    paint=mix(paint,vec3(.65,.71,.77),snow);
    float vis=visibility(point,n)*(traits.x>0.?.66+.34*ao:1.);
    float response=max(.0,dot(n,beamDirection()))*(traits.x==0.?1.:.33+.55*ao);
    float spark=gloss*pow(max(.0,dot(reflect(ray,n),beamDirection())),39.);
    vec3 direct=beamLight(.001*point.y)*(vis*sunTransmission(rel));
    vec3 sky=surfaceSky(point.y,rel.xz)*(traits.x==0.?vec3(1.37,1.27,1.10):vec3(1.87,1.71,1.49));
    vec3 light=paint*(sky*ao+direct*(response+through))+direct*spark;
    float depth=frame.stream.w*frame.weather.w*dist*.001;
    light=mix(light,(sky+beamLight(.25)*.19)*(1.-.74*wet),1.-exp(-depth));
    color=displayColor(precipitation(light,ray,dist));
}
