#version 450
#extension GL_GOOGLE_include_directive : require
#include "atmosphere.glsl"
#include "local_light.glsl"
#include "light.glsl"
#include "glazing.glsl"
#include "sign_colors.glsl"
layout(location=0) in vec3 origin;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
layout(location=3) flat in uvec3 style;
layout(location=4) flat in vec2 halfSize;
layout(location=5) in float aboveFloor;
layout(location=6) flat in float paneOffset;
layout(location=0) out vec4 color;
#include "shop_letters.glsl"
#include "billboards.glsl"

// Paint an invented shop in the language of its district. Bits 24–27
// follow the architecture region from regions.hpp.
uint vocabulary(uint region,uint word){
    return region==1u?23u+word:region==2u?39u+word:region==5u?55u+word:
           region==6u?tableLane(shop.california[word>>2u],word&3u):region==14u?71u+(word&7u):word;
}

float fascia(vec2 st, uint seed, float texel, bool vertical) {
    uint region=(seed>>24u)&15u, word=seed&15u;
    if(region==4u){
        // Loanwords on a Latin fascia must still describe this tenant.
        bool english=word==0u || word==2u || word==13u || word==14u;
        if(vertical || !english || (seed&0x180u)!=0u)
            return kana(st,word,texel,vertical,halfSize);
        if(word==14u)word=15u;
    }
    return lettering(st,vocabulary(region,word),halfSize,texel,vertical);
}

#include "shop_rooms.glsl"

vec3 bayRoom(vec2 st, vec2 slope, uint seed, float texel){
    // Sash frames remain in the facade plane while curtains sit behind it.
    vec2 q=st+.17*slope/max(halfSize,vec2(.15));
    float halfCurtain=.68-.29*float((seed>>14u)&7u)/7.;
    float wave=cos(q.x*36.)*(1.-smoothstep(.016,.09,texel));
    float curtain=smoothstep(halfCurtain-.04,halfCurtain+.04,abs(q.x));
    // Reflections, blind fabric and the interior all have separate depth.
    // Dark flats retain a little daylight. The tenant still controls lamps.
    vec3 image=vec3(0.);
    float close=1.-smoothstep(.039,.113,texel);
    if(close>0. && mappedRooms()){
        float c=float((seed*0x9e3779b9u)>>24u)/256.;
        vec2 room=max(2.*halfSize+.36,vec2(3.11,2.72));
        image=upperRoom(.5*room+st*halfSize,room,slope,texel,c,float(seed&255u)/255.,false)*close;
    }
    if(frame.site.w==1.){
        // Residents do not all draw their blinds to the same height.
        // Project a second curtain a little way behind the first one.
        float drop=float((seed>>7u)&255u)/255.;
        float roller=smoothstep(drop*1.29-.48,drop*1.29-.44,q.y);
        float rear=stroke(q.y-.18+.33*slope.y,.016,texel);
        float slat=fract((q.y-.63)*halfSize.y*23.);
        float fine=1.-smoothstep(.01,.047,texel);
        float night=1.-smoothstep(-.12,.09,frame.sun.y);
        float on=step(.65,float(seed&255u)/255.);
        vec3 lamp=mix(vec3(.38,.191,.074),vec3(.32,.243,.166),drop)*night*on;
        vec3 room=vec3(.009,.011,.013)*(.8+.2*wave)+lamp*(.39+.20*q.y);
        room+=image*((1.-night)*.68+lamp*4.17);
        room*=1.-.4*rear;
        vec3 fabric=vec3(.126,.111,.085)*(1.-.91*night)+lamp;
        if((seed&512u)!=0u)
            return mix(room,fabric*(.81+.21*wave),curtain);
        return mix(room,fabric*(.79+fine*(.27*slat-.098)),roller);
    }
    float roller=smoothstep(.26,.29,q.y+.043*wave);
    return mix(vec3(.009,.011,.012)+image*.47,vec3(.116,.096,.074)*(.8+.2*wave),max(curtain,roller));
}
void main() {
    vec3 delta=relativePoint(origin);
    float dist=max(.01,length(delta));
    vec3 ray=delta/dist;
    vec3 n=normalize(normal);
    if(style.z==43u && style.y==4u && dot(n,ray)>0.)n=-n;
    float facing=clamp(-dot(ray,n),.02,1.);
    float texel=2.*frame.upTan.w*dist/(frame.viewport.y*max(.22,facing));
    float solar=frame.sun.y;
    float day=smoothstep(-.12,.18,solar);
    float night=1.-smoothstep(-.09,.09,solar);
    float lit=max(.0,dot(n,beamDirection()));
    if(lit>0.)lit*=visibility(origin,n);
    uint seed=style.y,kind=style.z;
    vec3 srgb=vec3((style.x>>16u)&255u,(style.x>>8u)&255u,style.x&255u)/255.;
    vec3 paint=srgb*(srgb*(srgb*.305306011+.682171111)+.012522878);
    float rough=.08, glass=0.;
    float wet=weatherRain();
    float variation=float((seed>>8u)&255u)/255.;
    vec3 emission=vec3(0.);
    vec2 p=uv*halfSize;
    vec3 reflected=reflect(ray,n);
    vec3 sun=beamLight(origin.y*.001)*sunTransmission(delta);
    vec3 sky=surfaceSky(origin.y,delta.xz)*vec3(1.57,1.33,1.15);
    float ao=(.58+.32*n.y)*(.65+.35*smoothstep(.0,5.,aboveFloor));
    vec3 light=sun*lit+sky*ao+groundFill(origin.y,solar);
    float fine=1.-smoothstep(.023,.11,texel);
    if(kind==16u || kind==26u || kind==31u || kind==38u){
        // Cast stone and precast ledges. Dirt collects in the bottom edge.
        float grain=lattice(p*13.).x*(1.-smoothstep(.02,.17,texel));
        float run=lattice(p*vec2(3.2,.46)+float(seed%453u)).x;
        float edge=(1.+uv.y)*halfSize.y;
        paint*=.96+.13*grain+.089*run-.21*(1.-smoothstep(.0,.11,edge));
        if((kind==26u || kind==31u) && abs(n.y)<.5){
            // Drag the moulding along a rail, or flute the shaft of a pier.
            bool upright=halfSize.y>halfSize.x;
            float w=upright?halfSize.x:halfSize.y;
            float u=upright?uv.x:uv.y;
            float reveal=stroke((abs(u)-.72)*w,.011,texel);
            float flute=upright?cos(12.56*u):cos(7.2*u);
            paint*=1.+fine*(.124*flute-.31*reveal+.18*u);
            if(upright && halfSize.y>.59){
                float joint=stroke(fract(aboveFloor*2.26)-.5,.014,texel*1.2);
                paint*=1.-.22*joint*fine;
            }
        }
        rough=.028;
    }else if(kind==39u){
        vec2 q=origin.xz;
        float grit=lattice(q*27.).x;
        float wear=lattice(q*1.35).x;
        float joint=stroke(p.x,.008,texel);
        float tread=1.-smoothstep(.093,.335,abs(abs(p.x)-.71));
        paint*=.85+fine*(.198*grit-.33*joint)-.18*tread+.22*wear;
        rough=.022;
    }else if(kind==32u){
        // Weatherboards catch light along the lower lip. Filtering the
        // seam in metres removes the shimmer between adjoining houses.
        float grain=lattice(p*vec2(3.1,10.7)+variation*41.).x;
        float streak=lattice(p*vec2(1.6,.29)+variation*13.).x;
        paint*=.95+fine*(.18*grain+.13*streak);
        if((seed&0x80000000u)!=0u && abs(n.y)<.25){
            float pitch=.138+.043*variation;
            float course=aboveFloor/pitch;
            float lip=fract(course);
            float board=hash12(vec2(floor(course),variation))-.5;
            float seam=stroke((lip-.92)*pitch,.006,texel);
            float edge=stroke((lip-.816)*pitch,.004,texel);
            paint*=1.+fine*(.075*board-.38*seam+.15*edge+.079*lip);
        }
        rough=.023;
    }else if(kind==33u && abs(n.y)<.45 && halfSize.x>.48){
        // Raised garage panels with recessed rails and an optional row
        // of narrow transom lights. The leaves turn darker at the jamb.
        vec2 grid=vec2(halfSize.x>1.46?5.:4.,4.);
        vec2 run=2.*halfSize/grid;
        vec2 at=.5*(uv+1.)*grid;
        vec2 panel=(fract(at)-.5)*run;
        vec2 inset=.5*run-abs(panel);
        float e=min(inset.x,inset.y);
        float groove=stroke(e-.057,.017,texel);
        float mould=stroke(e-.093,.012,texel);
        float rim=min(halfSize.x-abs(p.x),halfSize.y-abs(p.y));
        paint*=.78+.13*uv.y+fine*(.23*mould-.37*groove-.46*stroke(inset.y,.006,texel));
        paint*=.39+.61*smoothstep(.01,.12,rim);
        if(at.y>3. && (seed&64u)!=0u){
            float lite=rectangle(panel,run*vec2(.375,.268),.021,texel);
            paint*=1.-.95*lite;
            emission=lite*(sky*.072+vec3(.023,.014,.007)*night);
        }
        rough=.045;
    }else if(kind==35u && abs(n.y)<.21){
        // Painted bargeboards, a fan of radiating sticks and a small
        // attic louvre in the gable already present on the parent roof.
        float rake=(.5*(1.-uv.y)-abs(uv.x))*halfSize.y*1.74;
        vec3 trim=vec3(.74,.635,.47);
        vec2 q=vec2(p.x,p.y+halfSize.y);
        float angle=atan(q.y,abs(q.x)+.001);
        float ray=stroke((fract(angle*8.)-.5)*length(q),.075,texel*4.);
        float hub=length(q);
        paint*=.88+.19*uv.y;
        paint=mix(paint,trim,.73*ray*fine);
        paint=mix(paint,trim,.9*stroke(rake-.087,.056,texel));
        float louvre=1.-smoothstep(.31-texel,.345+texel,hub);
        paint=mix(paint,vec3(.027,.029,.029)*(.8+.4*fract(q.y*17.)),louvre);
        paint+=.23*stroke(hub-.351,.022,texel);
    }else if(kind==35u && n.y>.15){
        float course=fract(p.y/.237);
        float shingle=stroke((course-.5)*.237,.013,texel);
        paint=vec3(.062,.053,.049)*(.89+fine*(.13*course-.48*shingle));
        rough=.014;
    }else if(kind==37u && abs(n.y)<.33){
        float z=fract(p.x/.172)-.5;
        float tooth=stroke(z*.172,.046,texel)*stroke(p.y,.6*halfSize.y,texel);
        float band=stroke(abs(p.y)-.77*halfSize.y,.011,texel);
        paint=mix(paint,vec3(.53,.46,.34),fine*(tooth*.68+band*.31));
        paint*=.79+.21*uv.y;
        rough=.035;
    }else if(kind==48u){
        float rim=stroke(uv.y+.914,.054,texel*17.);
        paint*=.89+.37*uv.y+.46*rim;
        rough=.283;
        emission=vec3(1.,.764,.511)*night*.166*rim;
    }else if(kind==47u && abs(n.y)<.5 && halfSize.x>.05){
        float shift=float(seed&3u);
        float fold=.5+.5*cos(uv.x*5.9+shift*3.4+.19*uv.y);
        float seam=stroke((1.-abs(uv.x))*halfSize.x-.012,.005,texel);
        float selvage=stroke((1.+uv.y)*halfSize.y-.025,.004,texel);
        vec2 st=vec2((uv.x+2.*shift-3.)*.25,uv.y);
        vec2 size=vec2(4.*halfSize.x,halfSize.y);
        float ink=kana(-st*vec2(1.,1.19),seed>>8u,texel,false,size);
        paint=mix(paint,vec3(.726,.652,.51),max(ink,selvage*.64));
        paint*=.72+.26*fold+fine*(.12*lattice(p*24.).x-.29*seam);
        light+=.125*sky;
        emission=paint*vec3(1.,.52,.213)*night*.158;
        rough=.029;
    }else if(kind==46u){
        float ring=1.-smoothstep(.004,.017,texel);
        float rib=ring*cos(uv.y*53.);
        float falloff=1.-uv.y*uv.y*.53;
        float ink=0.;
        if((seed>>8u)!=0u && texel<.018)
            ink=kana(-uv,seed>>8u,texel,true,vec2(.097,halfSize.y));
        paint*=falloff*(.96+.126*rib+.17*ring*lattice(p*51.).x);
        paint=mix(paint,vec3(.008,.005,.003),ink);
        emission=paint*vec3(1.,.697,.423)*(.38+.70*night)*(.76+.24*facing);
        rough=.012;
    }else if(kind==45u){
        float rim=1.-abs(uv.y);
        if(seed<=2u){
            float glow=1.-.3*uv.y*uv.y;
            paint*=.38+.52*smoothstep(.03,.23,rim);
            emission=vec3(1.,.635,.317)*(.316+1.21*night)*glow;
        }else{
            float lathe=stroke(rim-.42,.14,min(.26,texel/halfSize.y));
            paint*=.82+.51*lathe;
        }
        rough=.196;
    }else if(kind==44u && abs(n.y)<.15 && halfSize.x>.058){
        // An actual menu at the door, repeated in miniature on each table.
        bool italian=(seed>>24u&15u)==5u;
        bool folded=halfSize.x<.2;
        vec2 size=vec2(.249,.392);
        vec2 point=-uv*size;
        vec2 inset=size-abs(point);
        float d=min(inset.x,inset.y);
        float aa=texel*size.x/halfSize.x;
        float pin=stroke(d-.044,.004,aa);
        float inside=smoothstep(.024-aa,.024+aa,d);
        float dust=lattice(point*68.).x;
        vec3 enamel=vec3(.018,.026,.025)*(.845+.53*dust);
        vec3 chalk=vec3(.81,.724,.544);
        float letters=0.;
        if(aa<.043 && d>.021){
            float row=clamp(floor((point.y+.141)/.088),0.,3.);
            uint item=italian?(row==0.?94u:row==1.?60u:row==2.?95u:58u):
                              (row==0.?90u:row==1.?91u:row==2.?92u:10u);
            bool header=point.y<-.172;
            vec2 line=vec2(.189,header?.06:.042);
            float y=header?-.255:row*.088-.095;
            letters=lettering((point-vec2(0.,y))/line,header?89u:item,line,aa,false);
        }
        float rule=stroke(abs(point.y-.061)-.233,.003,aa)*stroke(point.x,.124,aa);
        float accent=stroke(length((point-vec2(0.,.246))*vec2(.56,1.))-.023,.004,aa);
        float fade=1.-smoothstep(.009,.041,aa);
        float mark=max(letters,fade*max(pin,max(rule,accent)));
        enamel=mix(enamel,chalk,mark*(.83+.17*dust));
        paint=mix(paint,enamel,inside);
        float lamp=smoothstep(-1.3,1.,uv.y);
        emission=paint*vec3(1.,.683,.416)*night*(folded?.08:.13+.64*lamp);
        rough=.034;
    }else if(kind==43u){
        if(seed==4u){
            // Fibres of a woven cafe chair. Average the two diagonals
            // before a strand falls below a pixel.
            vec2 strand=fract(vec2(uv.x+uv.y,uv.x-uv.y)*4.);
            vec2 d=abs(strand-.5);
            float weave=1.-smoothstep(.11,.26,min(d.x,d.y));
            float fade=1.-smoothstep(.009,.032,texel);
            float edge=max(abs(uv.y),abs(uv.x));
            vec3 fibre=mix(paint,vec3(.612,.477,.32),clamp(.43+fade*(weave-.44)*.95,.04,1.));
            paint=mix(fibre,vec3(.513,.262,.12),smoothstep(.79,.841,edge));
            paint*=.93+.18*uv.y-.35*stroke(edge-.808,.023,texel*2.);
            paint+=vec3(.195,.16,.071)*stroke(edge-.91,.018,texel*2.);
            light+=.21*sky;
        }else if(seed==3u){
            float rim=stroke((length(uv)-.92)*halfSize.x,.009,texel);
            paint*=.931-.22*rim+.107*lattice(p*13.).x;
        }else{
            paint*=.75+.184*uv.y;
            emission=sky*(.05+.08*pow(1.-facing,3.));
        }
        rough=.187;
    }else if(kind==42u){
        // Raised panels on a shop-window stall riser. A thin bevel
        // catches skylight and the lower rail gathers street grime.
        float count=max(1.,floor(halfSize.x*2.36+.5));
        vec2 extent=vec2(halfSize.x/count,halfSize.y);
        vec2 q=vec2((fract(.5*(uv.x+1.)*count)-.5)*2.*extent.x,p.y);
        vec2 edge=extent-abs(q);
        float d=min(edge.x,edge.y);
        float raised=smoothstep(.049-texel,.071+texel,d);
        float groove=stroke(d-.067,.013,texel);
        float gloss=stroke(d-.09,.008,texel);
        float wear=lattice(p*vec2(17.,4.)+float(seed&127u)).x;
        paint*=.77+.23*uv.y+fine*(.21*wear-.51*groove+.34*raised);
        paint+=vec3(.036,.025,.017)*gloss*fine;
        rough=.063;
    }else if(kind==41u){
        // A row of small recessed downlights on the underside of an
        // entrance hood. Keep the beam apertures off the vertical lips.
        float edge=(1.-abs(uv.y))*halfSize.y;
        paint*=.72+.38*smoothstep(.0,.062+texel,edge);
        if(n.y<-.7){
            float count=max(1.,floor(halfSize.x*1.5+.6));
            float x=(fract(.5*(uv.x+1.)*count)-.5)*2.*halfSize.x/count;
            vec2 pt=vec2(x,p.y+.25*halfSize.y);
            float radius=min(.053,halfSize.y*.41);
            float d=length(pt);
            float hole=1.-smoothstep(radius-texel,radius+texel,d);
            float bevel=stroke(d-radius-.012,.011,texel);
            paint=mix(paint,vec3(.162,.138,.099),bevel);
            emission=vec3(1.,.654,.314)*(hole*2.31+.061/(.62+50.*dot(pt,pt)));
        }
        rough=.082;
    }else if(kind==40u){
        float hem=min((1.-abs(uv.y))*halfSize.y,(1.-abs(uv.x))*halfSize.x);
        paint*=.63+.26*smoothstep(.0,.049,hem);
        paint*=.91+.164*lattice(p*8.).x;
        light+=sky*.136;
        rough=.024;
    }else if(kind==18u){
        float stripe=fract(p.x*3.65);
        float aa=min(.46,texel*2.);
        float white=1.-smoothstep(.21-aa,.21+aa+.001,abs(stripe-.5));
        if((seed&3u)==1u)paint=mix(paint,vec3(.67,.57,.43),white*.67);
        float hem=stroke((fract(p.x*.824)-.5)/.824,.016,texel);
        float fold=.083*cos(20.21*p.x+.28*p.y)+.056*cos(39.74*p.x-.867*p.y);
        float worn=lattice(p*vec2(7.,.74)).x;
        float edge=stroke((1.-abs(uv.x))*halfSize.x-.051,.016,texel);
        paint*=.936+fine*(fold-.29*hem-.33*edge)+.136*worn;
        light+=sky*.14+sun*max(0.,-dot(n,beamDirection()))*.128;
        rough=.019;
    }else if(kind==19u && abs(n.y)<.5 && halfSize.x>.105){
        bool video=(seed&0x40000000u)!=0u;
        bool vertical=(seed&0x20000000u)!=0u;
        vec2 st=-uv;
        float frameEdge=min((1.-abs(st.x))*halfSize.x,(1.-abs(st.y))*halfSize.y);
        float panel=smoothstep(.012,.03+texel,frameEdge);
        vec3 cream=vec3(1.,.874,.648);
        if(video){
            vec3 image=programme(st,halfSize,seed,texel);
            // LED cabinets meet along dark expansion joints. Daytime
            // displays need more output against a sunlit elevation.
            vec2 seam=abs(fract((p+halfSize)*vec2(.91,1.62))-.5);
            float joint=stroke(max(seam.x,seam.y)-.5,.005,texel)*fine;
            float tint=hash12(floor((p+halfSize)*vec2(.91,1.62)));
            emission=panel*image*(.73+.73*day)*(.965+.06*tint-.22*joint);
            paint*=.19;
        }else{
            uint region=seed>>24u&15u;
            bool canvas=halfSize.y<.148;
            bool enamel=region!=4u && region!=6u && !canvas;
            bool boxLight=region==4u && (vertical || (seed&256u)!=0u);
            // Vary the tracking and width by trade. Leave margins clear
            // on small hanging signs and the ends of an awning.
            if(!vertical && halfSize.x>2.2*halfSize.y)
                st.x*=mix(.848,1.17,variation);
            if(canvas)st*=vec2(.78,.844);
            float ink=fascia(st,seed,texel,vertical);
            float trim=stroke(frameEdge-.044,.005,texel)*fine;
            float pin=stroke(frameEdge-.061,.003,texel)*fine;
            vec3 pigment=(seed&32u)!=0u?vec3(.883,.616,.267):cream;
            float dark=stroke(frameEdge-.026,.009,texel);
            if(canvas){
                paint*=.81+.18*uv.y+fine*.064*cos(p.x*21.);
                if(dot(paint,vec3(.26,.63,.11))>.18)pigment=vec3(.044,.024,.018);
                ink=max(ink,.76*trim);
            }else if(boxLight){
                paint=mix(paint,vec3(.697,.632,.512),panel);
                pigment=(seed&512u)!=0u?vec3(.463,.046,.029):vec3(.021,.024,.029);
            }else{
                paint*=.784+.173*uv.y+fine*(.082*lattice(p*vec2(3.,9.)).x-.34*dark);
                paint=mix(paint,pigment,(enamel?.69:.29)*max(trim,.51*pin));
            }
            if(fine>0. && enamel && halfSize.y>.151 && !vertical){
                float chip=fascia(st+vec2(.007,-.009)/halfSize,seed,texel,false);
                paint*=1.-.73*chip;
            }
            paint=mix(paint,pigment,ink);
            float lamp=.023+.47*night;
            if(boxLight){
                emission=panel*paint*(.161+.254*night);
                paint*=.71;
            }else{
                emission=panel*(pigment*ink*lamp+paint*(vertical?.453:.074)*night);
                if(enamel){
                    float lamps=max(1.,floor(2.*halfSize.x/2.19+.5));
                    float phase=fract(.5*(uv.x+1.)*lamps)-.5;
                    vec2 q=vec2(phase*2.*halfSize.x/lamps,(1.-uv.y)*halfSize.y);
                    float spot=1./(1.+18.*dot(q,q));
                    emission+=paint*vec3(1.,.723,.398)*night*(.023+.41*spot);
                }
            }
        }
        paint*=.6+.4*panel;
    }else if(kind==24u || kind==25u || (kind==20u && (seed&0x80000000u)!=0u)){
        bool door=kind==20u;
        bool shutter=kind==25u;
        float run=door?.41:.182;
        float panel=fract((p.x+halfSize.x)/run);
        float fibre=lattice(p*vec2(39.,3.)+float(seed&127u)).x;
        float join=stroke((panel-.5)*run,.006,texel);
        paint*=.92+fine*(.36*fibre-.51*join+.19*panel);
        if((door || shutter) && abs(n.y)<.5){
            vec2 border=halfSize-abs(p);
            float inside=smoothstep(.035,.056+texel,min(border.x,border.y));
            if(shutter){
                float slat=fract(p.y*16.+.5);
                paint*=1.+inside*fine*(.7*slat-.53);
                paint*=1.-.42*stroke(abs(uv.y)-.71,.032,texel);
            }else{
                vec2 q=vec2(abs(uv.x)-.42,abs(uv.y)-.38);
                float seam=rectangle(q,vec2(.316,.311),.018,texel);
                float inset=rectangle(q,vec2(.258,.279),.01,texel);
                paint*=1.+.3*uv.y-.57*seam+.42*inset;
                float slot=rectangle(uv-vec2(.0,.82),vec2(.78,.091),.011,texel);
                emission=slot*vec3(.14,.073,.031)*(.23+.76*night);
            }
        }
        rough=.056;
    }else if((kind==20u || kind==23u || kind==30u || kind==34u) && abs(n.y)<.6 && halfSize.x>.16){
        vec2 border=halfSize-abs(p);
        float edge=min(border.x,border.y);
        bool arch=kind==23u && (seed&0x40000000u)!=0u;
        if(arch){
            // The elliptical head is set within the existing rectangular
            // opening. Keep its stone surround opaque above the fanlight.
            float h=min(.79*halfSize.y,.95*halfSize.x);
            vec2 a=vec2(p.x,max(0.,p.y-halfSize.y+h+.066)*halfSize.x/h);
            edge=min(edge,halfSize.x-length(a)-.043);
            float joint=stroke(fract(atan(a.y,max(.001,abs(a.x)))*3.82)-.5,.023,texel*2.);
            paint*=1.-.26*joint-.29*stroke(edge-.016,.017,texel);
        }
        float pane=smoothstep(.033-texel,.05+texel,edge);
        if(arch){
            // Bronze fanlights and spring bars set back into cut stone.
            float h=min(.79*halfSize.y,.95*halfSize.x);
            float y=p.y-halfSize.y+h+.066;
            vec2 a=vec2(p.x,max(0.,y)*halfSize.x/h);
            float angle=atan(a.y,max(.001,abs(a.x)));
            float radius=length(a);
            float horizontal=stroke(y,.034,texel);
            float spokes=(seed&0x400000u)!=0u?4.:6.;
            float rays=stroke(radius*sin(angle*spokes+1.571)/spokes,.013,texel);
            float rim=stroke(radius-.298*halfSize.x,.017,texel);
            float radiusBar=max(rim,rays*smoothstep(.256,.31,radius/halfSize.x));
            float bars=max(horizontal,radiusBar*smoothstep(.0,.05,y));
            float bronze=max(bars,1.-smoothstep(.052-texel,.081+texel,edge));
            bronze*=smoothstep(-.009-texel,.009+texel,edge);
            paint=mix(paint,vec3(.038,.035,.026)*(1.+.18*uv.y),bronze);
            pane*=1.-bronze;
        }
        bool home=kind==30u || kind==34u;
        if(home && frame.site.w==1.){
            bool bay=kind==30u;
            float borderX=border.x-.097;
            float lintel=bay?.79:.95;
            float sill=bay?-.556:-.93;
            float y=min(lintel-uv.y,uv.y-sill)*halfSize.y;
            if(bay && (seed&3u)==2u)
                y=min(y,(lintel-uv.y)*halfSize.y-.087*uv.x*uv.x);
            float e=min(borderX,y);
            float upper=(sill+.61*(lintel-sill))*halfSize.y;
            float rail=stroke(p.y-upper,.023,texel);
            if(halfSize.x>.69)
                rail=max(rail,stroke(p.x,.042,texel));
            if(p.y>upper && (seed&32u)!=0u){
                float mullion=halfSize.x>.69?abs(p.x)-halfSize.x*.5:p.x;
                rail=max(rail,stroke(mullion,.012,texel));
            }
            pane=smoothstep(.024-texel,.035+texel,e)*(1.-rail);
            vec3 ivory=vec3(.674,.599,.45);
            paint=mix(paint,ivory,max(stroke(e,.052,texel),rail));
            paint*=1.-.66*stroke(e-.016,.013,texel);
            if(bay && uv.y<-.627){
                vec2 panel=vec2(fract((uv.x+1.)*(halfSize.x>.8?1.:.5))-.5,uv.y+.805);
                float reveal=rectangle(panel,vec2(.423,.096),.018,texel);
                float raised=rectangle(panel,vec2(.374,.074),.009,texel);
                paint*=1.-.44*reveal+.34*raised;
            }
            edge=e;
        }else if(kind==30u){
            float sash=stroke(uv.y-.092,.019,texel);
            if(halfSize.x>.65)sash=max(sash,stroke(p.x,.019,texel));
            pane*=rectangle(uv-vec2(.0,.15),vec2(.84,.65),.023,texel)*(1.-sash);
            paint*=1.-.27*stroke(uv.y+.71,.041,texel);
        }
        vec2 slope=vec2(dot(ray,vec3(-n.z,0.,n.x)),ray.y)/max(.043,facing);
        vec3 room=home?bayRoom(uv,slope,seed,texel):shopRoom(p,slope,seed,texel,kind==20u);
        if(kind==20u && texel<.041 && (seed&0xc00000u)==0u){
            // Small reversible placards hang against the inside of the door.
            vec2 tag=p+.034*slope-vec2(halfSize.x*.45,.461);
            vec2 card=vec2(.123,.061);
            float plate=rectangle(tag,card,.007,texel);
            float loop=stroke(abs(tag.x)-.085+.62*(tag.y-.06),.003,texel);
            float cord=loop*stroke(tag.y-.127,.071,texel);
            room*=1.-cord*.82;
            if(plate>0.){
                float ink=lettering(-tag/card,88u,card,texel,false);
                room=mix(room,vec3(.012,.012,.016)+vec3(.69,.36,.158)*ink,plate);
            }
        }
        if(kind==23u && (style.x>>24u)!=0u && texel<.061){
            // Screen-printed lettering sits on the glass, in front of the
            // merchandise. The name follows a shallow arc in gold leaf.
            uint label=style.x>>24u;
            uint word=vocabulary(label>>4u,label&15u);
            vec2 size=vec2(min(.79,halfSize.x*.724),.118);
            float x=p.x/size.x;
            float y=aboveFloor-1.516+.093*x*x;
            vec2 sign=-vec2(p.x,y)/size;
            float ink=lettering(sign,word,size,texel,false);
            float border=stroke(abs(y)-.121,.005,texel)*stroke(x,.79,texel/size.x);
            float mark=stroke(length(vec2(p.x,aboveFloor-1.28))-.031,.006,texel);
            float coverage=max(ink,max(.74*border,mark)*fine);
            vec3 foil=vec3(.639,.417,.172);
            float gleam=.68+.24*sin(p.x*12.+19.*facing)+.139*uv.y;
            room=mix(room,foil*gleam*(.34+.921*day),coverage);
        }
        // A pane bows out very slightly between its seals. Grazing rays
        // and the rain film disturb the reflected street before tracing.
        if(!home && fine>0.){
            vec2 warp=uv*uv*uv*.009;
            if(wet>.01){
                vec2 run=vec2(p.x,aboveFloor)*vec2(37.,1.91);
                warp+=vec2(lattice(run).x,lattice(run+3.).x*.29)*wet*.019;
            }
            reflected=normalize(reflected+fine*(vec3(-n.z,0.,n.x)*warp.x+vec3(0.,warp.y,0.)));
        }
        vec3 image=reflectedGlazing(origin,reflected,n,solar,dist,texel,aboveFloor,false);
        float fresnel=.16+.17*day+.55*pow(1.-facing,2.4);
        if(home && frame.site.w==1.)
            fresnel=.091+.12*day+.57*pow(1.-facing,2.4);
        float shadow=.49+.51*smoothstep(.03,.24,edge);
        if(!home){
            float seal=stroke(edge-.031,.012,texel)*fine;
            paint*=1.-.76*seal;
            if(kind==20u){
                shadow*=.49+.42*smoothstep(.041,.349,edge);
                shadow*=.81+.19*smoothstep(.03,.34,border.y);
            }else{
                shadow*=.63+.37*smoothstep(.02,.33,halfSize.y-p.y);
            }
            float br=stroke(edge-.014,.005,texel)*fine;
            paint+=vec3(.124,.107,.072)*br;
        }
        emission=pane*mix(room*shadow*(1.-.23*day),image,fresnel);
        glass=pane*fresnel*(1.-.51*night);
        paint*=1.-pane*.96;
        rough=.15;
    }else if(kind==17u){
        // Brushed metal pulls and surrounds. Broad reflected light is
        // strongest at a rolled edge, interrupted by a fine dark joint.
        vec2 gap=halfSize-abs(p);
        float edge=min(gap.x,gap.y);
        float rim=1.-smoothstep(.001,.013+texel,edge);
        float bevel=(gap.x<gap.y?uv.x:uv.y)*rim;
        float gleam=.5+.5*bevel;
        paint*=.88+fine*(.31*bevel-.286*stroke(edge-.017,.004,texel));
        vec3 tint=mix(vec3(1.),paint,.486);
        emission=(sky*.125+sun*.021*lit)*tint*(.16+gleam*gleam)*fine;
        rough=.416;
    }else if(kind==28u){
        vec2 at=p*vec2(21.,27.)+float((seed>>9u)&255u);
        float leaves=lattice(at*1.94).x;
        float bud=lattice(at*.88).x;
        vec3 petals=(seed&1u)==0u?vec3(.36,.035,.028):vec3(.54,.225,.172);
        if((seed&2u)==0u)paint=mix(paint,petals,smoothstep(.137,.351,bud+.44*leaves));
        paint*=.97+1.15*leaves+.61*bud;
        light+=sky*.13+sun*.061;
        rough=.012;
    }else if(kind==29u){
        if(abs(n.y)<.5 && halfSize.x>.3){
            vec2 fan=p-vec2(.116,.0);
            float r=length(fan);
            float grille=stroke(fract(p.y*67.)-.5,.115,texel*32.);
            float rim=stroke(r-.191,.012,texel);
            float vent=1.-smoothstep(.17,.185+texel,r);
            float hub=1.-smoothstep(.039,.052+texel,r);
            float cover=stroke(p.x+.126,.005,texel);
            paint*=1.-vent*(.88-.42*grille-.35*hub)-.24*rim-.49*cover;
        }else paint*=.82-.27*stroke(fract(p.y*31.)-.5,.22,texel*16.);
        rough=.088;
    }else {
        rough=kind==17u?.41:.176;
        float sheen=pow(1.-facing,3.);
        emission+=sky*(.015+.12*sheen)*smoothstep(-.3,.85,reflected.y);
    }
    float upward=smoothstep(.47,.95,n.y);
    paint*=1.-.27*wet;
    paint=mix(paint,vec3(.79,.84,.88),upward*smoothstep(.0,.86,snowfall()));
    float glint=pow(max(0.,dot(reflected,beamDirection())),88.);
    vec3 radiance=light*paint+sun*lit*glint*(rough+.44*wet)+emission;
    color=displayColor(aerialPerspective(radiance,ray,dist*.001,origin.y*.001,1.));
    if (temporalScene && color.a == 1. && dist < 600.)
        color.a = localY(emission) > .5 * localY(radiance) ? skipLocalLight :
                  diffuseHint(paint, paint * sun * lit, radiance);
    if(temporalScene && glass>.02)color.a=-glass;
}
