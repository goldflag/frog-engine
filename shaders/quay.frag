#version 450
#extension GL_GOOGLE_include_directive : require
#include "atmosphere.glsl"
#include "light.glsl"
#include "materials.glsl"

layout(location=0) in vec3 origin;
layout(location=1) flat in vec3 normal;
layout(location=2) in vec3 uv;
layout(location=3) flat in uvec3 style;
layout(location=0) out vec4 color;

// Ashlar, expansion joints and paving. Distances are metric. Integrate
// the joints away before the narrow bands alias at a grazing angle.
void courses(inout vec3 stone,inout vec2 slope,vec2 p,vec2 unit,float texel,bool stagger){
    vec2 cell=p/unit;
    if(stagger)cell.x+=.5*mod(floor(cell.y),2.);
    float variation=hash12(floor(cell))-.5;
    vec2 q=fract(cell)-.5;
    vec2 edge=(.5-abs(q))*unit;
    float distanceM=min(edge.x,edge.y);
    float radius=max(.002,.66*texel);
    float grout=1.-smoothstep(.011-radius,.011+radius,distanceM);
    float fade=1.-smoothstep(.07,.33,texel);
    stone*=1.+fade*(variation*.24-.46*grout);
    vec2 bevel=sign(q)*(1.-smoothstep(vec2(.005),vec2(.026+radius),edge));
    slope+=bevel*fade*.32;
}

void main(){
    vec3 relative=relativePoint(origin);
    float dist=max(.01,length(relative));
    vec3 ray=relative/dist;
    vec3 n=normal;
    float texel=max(.001, max(length(dFdx(uv.xy)),length(dFdy(uv.xy))));
    vec3 along=dFdx(origin)*dFdy(uv.y)-dFdy(origin)*dFdx(uv.y);
    bool top=n.y>.5;
    uint city=style.y;
    bool wall=style.z==32u;
    bool stone=wall || style.z==33u || style.z==36u;
    float above=origin.y-atlas.water.x;
    vec2 p=uv.xy;
    vec3 s=vec3((style.x>>16)&255u,(style.x>>8)&255u,style.x&255u)/255.;
    vec3 paint=s*(s*(s*.305306011+.682171111)+.012522878);
    float wet=weatherRain();
    float ao=1.;
    float gloss=stone?.022:.21;
    if(stone){
        vec2 slope=vec2(0.);
        if(texel<.41){
            bool block=city<2u && wall && !top;
            vec2 size=top ? vec2(1.22,.76) : block ? vec2(1.19,.48) : vec2(3.04,1.67);
            if(!wall)size=vec2(1.55,4.);
            bool paving=wall && top && hasScans();
            bool limestone=block && city==0u && hasScans();
            if(!paving)courses(paint,slope,p,size,texel,block || top);
            if(hasScans()){
                // The photographed paving carries its own joints. On
                // the wall the scan supplies grain and the procedural
                // pattern keeps the mortar in scale with the cornice.
                int material=limestone?stoneScan:top || city>=2u?concreteScan:graniteScan;
                float scale=paving ? (city==0u?2.5:4.7) : limestone ? 3.35 : 5.6;
                if (paving && hasDetailScans() && city!=1u) {
                    material = city==0u ? cobbleScan : paversScan;
                    scale = city==0u ? 2.62 : 3.21;
                }
                SurfaceScan scan=detailScan(material,p/scale,texel/scale);
                float detail=1.-smoothstep(.035,.31,texel);
                float strength=paving?.88:limestone?.47:.21;
                paint*=mix(vec3(1.),scan.color,detail*strength);
                slope+=scan.slope*detail*strength;
                gloss*=1.25-.56*scan.rough;
            }
        }
        float blotch=lattice(p*vec2(.31,.72)).x;
        float streak=lattice(p*vec2(3.24,.45)).x;
        paint*=1.+.25*blotch+.12*streak*(1.-smoothstep(.05,.51,texel));
        if(top && wall){
            // Sand and water collect against the coping. Foot traffic
            // wears the central strip to a slightly smoother finish.
            ao*=.75+.25*smoothstep(.52,1.49,p.y);
            paint*=.75+.14*smoothstep(1.,2.,p.y);
            if (city==2u) {
                paint *= vec3(1.13,.83,.67);
                float border = 1.-smoothstep(.025,.051+texel,abs(p.y-1.23));
                paint = mix(paint,vec3(.49,.46,.41),border);
            }
            if (city==3u)paint*=vec3(.93,.99,1.063);
            float seam=1.-smoothstep(.023,.036+texel,abs(p.y-.91));
            paint*=1.-.28*seam*(1.-smoothstep(.018,.16,texel));
        }else if(!top){
            float tide=city==1u?1.69:city==0u?.77:.86;
            float h=above+.18*blotch+.065*streak;
            float damp=1.-smoothstep(tide*.43,tide+.085,h);
            float wash=lattice(p*vec2(.83,.15)).x+.35*streak;
            paint*=1.-.26*smoothstep(.08,.48,wash)*smoothstep(.12,1.5,uv.z);
            float moss=1.-smoothstep(.18,tide*.78,h);
            paint=mix(paint,paint*vec3(.44,.48,.41),damp);
            paint=mix(paint,vec3(.041,.054,.031),moss*.58);
            wet=max(wet,damp*.9);
            // Projecting stones shelter a dark band beneath the string course.
            if(wall)ao*=.63+.37*smoothstep(.27,.71,uv.z);
            ao*=.55+.45*smoothstep(.02,.64,h);
        }
        vec3 tangent=top && dot(along,along)>1.e-19 ? normalize(along) : vec3(-n.z,0.,n.x);
        n=normalize(n+tangent*slope.x+cross(tangent,n)*slope.y);
    }else if(style.z==37u){
        float grain=lattice(p*vec2(19.,.82)).x;
        paint*=.89+.28*grain;
        gloss=.042;
    }else if(style.z==39u){
        float rust=lattice(p*vec2(6.,.8)).x+.5*lattice(p*.72).x;
        paint=mix(paint,vec3(.117,.054,.023),smoothstep(.21,.55,rust));
        wet=max(wet,1.-smoothstep(.06,.44,above));
        gloss=.079;
    }else if(style.z==41u){
        float flute=sin(uv.x*150.79645);
        paint*=1.+.24*flute*(1.-smoothstep(.008,.036,texel));
    }else{
        float grit=lattice(p*vec2(11.,2.)).x*(1.-smoothstep(.021,.13,texel));
        paint*=1.+.21*grit;
    }
    vec3 sun=beamLight(origin.y*.001) * sunTransmission(relative);
    vec3 sky=surfaceSky(origin.y,relative.xz)*vec3(1.48,1.3,1.14);
    float direct=max(0.,dot(beamDirection(),n));
    if(direct>0.)direct*=visibility(origin,normal);
    vec3 reflected=reflect(ray,n);
    float facing=clamp(-dot(ray,n),0.,1.);
    float sheen=pow(1.-facing,4.);
    paint*=1.-.31*wet;
    if(top)paint=mix(paint,vec3(.82,.84,.86),smoothstep(.0,.84,snowfall()));
    vec3 indirect=sky*(.52+.42*n.y)+vec3(.029,.024,.018)*smoothstep(-.1,.18,frame.sun.y);
    vec3 result=paint*(sun*direct+indirect)*ao;
    result+=sun*direct*pow(max(0.,dot(reflected,beamDirection())),88.)*(gloss+.32*wet);
    result+=sky*sheen*(gloss+.26*wet)*smoothstep(-.23,.51,reflected.y);
    float night=1.-smoothstep(-.052,.114,frame.sun.y);
    if (night>0.) {
        const vec3 tint[4]=vec3[](vec3(1.,.56,.21),vec3(1.,.71,.38),
                                  vec3(.54,.91,.73),vec3(1.,.89,.72));
        if(style.z==9u)
            result+=tint[city]*night*2.5;
        else if (stone || style.z==34u || style.z==35u) {
            // Measure from the standard on this same bank. Keep the wet
            // stone and railings dark beyond the lamp's pool.
            const vec4 period=vec4(38.,34.5,32.,25.2);
            const vec4 offset=vec4(2.17,.29,.76,.26);
            const vec4 height=vec4(4.01,4.91,.98,3.82);
            float x=abs(mod(p.x-2.7+.5*period[city],period[city])-.5*period[city]);
            float y=top ? p.y-offset[city] : -offset[city];
            float z=height[city]+atlas.water.w-above;
            float d2=dot(vec3(x,y,z),vec3(x,y,z));
            float power=city==2u ? .12 : 1.24;
            float incidence=top ? max(.0,z)*inversesqrt(.1+d2) : .14;
            float pool=night*power*incidence*(1.-smoothstep(54.,210.,d2))/(.58+d2);
            result+=tint[city]*pool*(paint+.078*wet)*ao;
        }
    }
    color=displayColor(aerialPerspective(result,ray,dist*.001,origin.y*.001, 1.));
}
