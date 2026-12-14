#ifndef FROG_BILLBOARDS
#define FROG_BILLBOARDS
#include "sign_colors.glsl"

// The sign is a surface in the city, with its own programme and clock.
// Compose in screen space local to the board, keeping product proportions
// constant on both the portrait towers and the wide pedestrian fascias.
float ellipse(vec2 p, float radius, float aa) {
    return 1.-smoothstep(radius-aa, radius+aa,length(p));
}
float rectangle(vec2 p, vec2 halfWidth, float radius, float aa) {
    vec2 q=abs(p)-halfWidth+radius;
    float d=length(max(q,vec2(0.)))+min(max(q.x,q.y),0.)-radius;
    return 1.-smoothstep(-aa,aa,d);
}
float stroke(float x,float width,float aa){
    return 1.-smoothstep(width-aa,width+aa,abs(x));
}
vec3 programme(vec2 st, vec2 size, uint seed, float footprint) {
    uint theme=(seed*0x9e3779b9u)>>29u;
    float time=frame.forwardTime.w;
    float phase=time*.27+float((seed>>14u)&31u);
    vec3 hue=signColor(theme);
    vec3 cream=vec3(.81,.75,.56);
    float dim=min(size.x,size.y);
    float aa=clamp(.72*footprint/dim,.003,.14);
    bool wide=size.x>size.y*1.27;
    vec2 p=(st-(wide?vec2(.49,0.):vec2(.0,.23)))*size/dim;
    vec2 baseline=wide?vec2(-.48,-.02):vec2(0.,-.66);
    vec2 area=wide?vec2(.43,.47):vec2(.81,.23);
    float bloom=exp(-dot(p,p)*1.4);
    float font=0.;
    vec3 c;
    if (theme==0u || theme==3u) {
        // Satin beverage can, rolled edges, a rotating ribbon and cold beads.
        vec2 q=mat2(.96,-.28,.28,.96)*p;
        c=hue*(.15+.57*bloom+.056*st.y);
        float r=rectangle(q,vec2(.303,.589),.065,aa);
        float rim=rectangle(q,vec2(.264,.609),.016,aa);
        float x=clamp(q.x/.30,-1.,1.);
        float gloss=.32+.51*sqrt(max(0.,1.-x*x))+.27*x;
        float shine=exp(-42.*(x+.53)*(x+.53))+.37*exp(-154.*(x-.78)*(x-.78));
        float stripe=stroke(q.y-.21*sin(x+phase),.116,aa);
        vec3 wrap=mix(hue,cream,stripe)*gloss+shine*.35;
        float beads=lattice(q*31.).x;
        wrap+=.19*smoothstep(.28,.45,beads)*(1.-smoothstep(.003,.027,aa));
        c=mix(c,vec3(.53,.55,.57)*(.46+shine),rim);
        c=mix(c,wrap,r);
        font=theme==0u?16.:17.;
    }else if(theme==1u || theme==6u){
        // Scrolling mountain or island panorama and a disk in thin haze.
        vec2 q=st*size/dim;
        float x=q.x+.13*sin(phase);
        c=mix(hue*.58,vec3(.95,.62,.36),smoothstep(-1.,.65,st.y));
        float disc=ellipse((st-vec2(.38,-.21))*size/dim,.37,aa);
        c+=cream*disc;
        for(int i=0;i<4;i++){
            float layer=float(i);
            float ridge=.16*layer-.12+.24*lattice(vec2(x*2.+layer,13.)).x+
                        .16*lattice(vec2(x*5.,layer)).x+.068*lattice(vec2(x*14.,layer)).x;
            c=mix(c,mix(hue,vec3(.003,.008,.021),.55+.145*layer),
                  smoothstep(ridge-aa,ridge+aa,st.y));
        }
        baseline=vec2(0.,.59);area=vec2(.87,.22);
        font=theme==1u?18.:19.;
    }else if(theme==2u){
        // The rim of a cup, coffee and a spiral of steamed milk.
        vec2 q=p*.89;
        c=vec3(.046,.019,.009)*(1.2+.45*sin(8.*st.x));
        c=mix(c,cream,ellipse(q,.517,aa));
        c=mix(c,cream*.8,stroke(length(q-vec2(.535,.022))-.132,.035,aa));
        c=mix(c,vec3(.108,.039,.014),ellipse(q,.47,aa));
        float r=length(q);
        float leaf=sin(45.*r+5.*sin(q.x*7.+.9*q.y)+q.y*12.);
        c=mix(c,mix(vec3(.41,.162,.054),cream,smoothstep(-.2,.43,leaf)),ellipse(q,.37,aa));
        font=0.;
    }else if(theme==4u){
        // Perfume flask on glass. Narrow specular strips track the display.
        vec2 q=mat2(.99,.14,-.14,.99)*p;
        c=mix(hue*.15,hue*.8,smoothstep(-.98,.73,st.x));
        float flash=exp(-95.*(q.x+.24+.026*sin(phase))*(q.x+.24+.026*sin(phase)));
        float shell=rectangle(q,vec2(.393,.345),.079,aa);
        c=mix(c,cream*(.41+.73*flash),rectangle(q+vec2(0.,.442),vec2(.125,.127),.019,aa));
        c=mix(c,vec3(.74,.56,.29)*(.71+.31*flash),shell);
        c=mix(c,hue*(.61-.62*q.y)+vec3(.49,.22,.057)*flash,
              rectangle(q,vec2(.354,.302),.061,aa));
        c=mix(c,cream,rectangle(q,vec2(.21,.105),.0,aa));
        c=mix(c,vec3(.019,.004,.005),lettering(q/vec2(.204,.119),12u,vec2(.204,.119)*dim,footprint,false));
        font=20.;
    }else{
        // Vinyl and an analogue watch share the same dimensional grooves.
        float r=length(p);
        c=hue*(theme==5u?.27+.31*st.x*st.x:.025+.058*bloom);
        float a=atan(p.y,p.x);
        float streak=pow(abs(sin(a+.2*sin(phase))),8.);
        float bezel=ellipse(p,.64,aa);
        c=mix(c,vec3(.031,.036,.041)+.44*streak,bezel);
        if(theme==5u){
            float grooved=cos(287.*r-time*2.)*(1.-smoothstep(.003,.012,aa));
            c=mix(c,vec3(.006+.128*streak+.012*grooved),ellipse(p,.615,aa));
            c=mix(c,hue,ellipse(p,.231,aa));
            c=mix(c,cream,ellipse(p,.024,aa));
            font=21.;
        }else{
            float marks=stroke(sin(6.*a),.118,aa*10.)*smoothstep(.445,.46,r);
            vec3 face=vec3(.008,.012,.018)+vec3(.026)*streak+.41*marks;
            float angle=.24*time;
            vec2 hand=mat2(cos(angle),sin(angle),-sin(angle),cos(angle))*p;
            face+=cream*rectangle(hand-vec2(.19,.0),vec2(.244,.014),.01,aa);
            face+=cream*rectangle(p-vec2(.0,-.116),vec2(.023,.161),.01,aa);
            c=mix(c,face,ellipse(p,.547,aa));
            font=22.;
        }
    }
    float text=lettering((st-baseline)/area,uint(font),size*area,footprint,false);
    c=mix(c,cream*1.22,text);
    return max(vec3(.0),c)*(.91+.07*cos(phase));
}
#endif
