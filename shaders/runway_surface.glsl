#ifndef FROG_RUNWAY_SURFACE
#define FROG_RUNWAY_SURFACE
#include "airfields.glsl"
#include "road_tools.glsl"
#include "materials.glsl"

// Survey paint is viewed obliquely. Filter each stroke along its own
// normal so a grazing pixel does not erase all longitudinal markings.
float paintLine(vec2 p,vec2 a,vec2 b,vec2 aa) {
    vec2 d=b-a;
    float len=length(d);
    d/=len;
    vec2 rel=p-(a+b)*.5;
    vec2 ortho=vec2(-d.y,d.x);
    float w=dot(abs(ortho),aa);
    float along=dot(abs(d),aa);
    return roadBand(dot(rel,ortho),.103,w)*roadBand(dot(rel,d),.5*len+.076,along);
}
float runwayFigure(int digit,vec2 p,vec2 aa) {
    if (digit==1)
        return max(paintLine(p,vec2(0,-.91),vec2(0,.93),aa),
                   paintLine(p,vec2(-.35,.61),vec2(0,.93),aa));
    if (digit==7)
        return max(paintLine(p,vec2(-.4,.91),vec2(.4,.91),aa),
                   paintLine(p,vec2(-.17,-.91),vec2(.4,.91),aa));
    if (digit==4)
        return max(max(paintLine(p,vec2(.17,-.91),vec2(.17,.91),aa),
                       paintLine(p,vec2(-.43,-.16),vec2(.17,.91),aa)),
                   paintLine(p,vec2(-.43,-.16),vec2(.43,-.16),aa));
    if (digit==2)
        return max(max(max(paintLine(p,vec2(-.4,.91),vec2(.4,.91),aa),
                          paintLine(p,vec2(.4,.91),vec2(.4,.32),aa)),
                      paintLine(p,vec2(-.4,-.91),vec2(.4,.32),aa)),
                   paintLine(p,vec2(-.4,-.91),vec2(.4,-.91),aa));
    // Digits zero to nine, then L, C, R.
    float mark=0.;
    if (digit!=10)
        mark=paintLine(p,vec2(-.39,.91),vec2(.39,.91),aa);
    if (digit!=12)
        mark=max(mark,paintLine(p,vec2(-.39,-.91),vec2(.39,-.91),aa));
    if (digit!=0 && digit!=10 && digit!=11)
        mark=max(mark,paintLine(p,vec2(-.39,0),vec2(.39,0),aa));
    if (digit!=3)
        mark=max(mark,paintLine(p,vec2(-.39,.9),vec2(-.39,(digit==9 || digit==5)?.05:-.9),aa));
    if (digit<10 || digit==12)
        mark=max(mark,paintLine(p,vec2(.39,(digit==5 || digit==6)?-.05:.9),
                               vec2(.39,digit==12?.05:-.9),aa));
    if (digit==12)
        mark=max(mark,paintLine(p,vec2(.0,-.03),vec2(.39,-.91),aa));
    return mark;
}
float runwayMarkings(Runway r,vec2 p,vec2 aa) {
    float w=r.section.y;
    int flags=int(r.marking.w);
    bool major=(flags&262144)!=0;
    float side=p.y<0. ? 1. : -1.;
    int signCode=side>0. ? flags & 255 : (flags>>8) & 255;
    vec2 q=p*side;
    float x=abs(q.x);
    float shift=side>0.?r.marking.x:r.marking.y;
    float t=r.section.x+q.y-shift;
    float paint=roadBand(x-w+.49,.225,aa.x);
    float first=(signCode>>6)>0 ? 99. : 76.;
    if(t<0.) {
        // Guide arrows on pavement ahead of a displaced threshold.
        float phase=roadCycle(t+26.,48.);
        float dash=roadBand(q.x,.23,aa.x)*roadBand(phase+7.,9.,aa.y);
        float chevron=roadBand(phase+3.*x-13.,.72,aa.y+aa.x*3.)*roadBand(x,4.,aa.x);
        return max(paint,max(dash,chevron));
    }
    if (t<41.+aa.y) {
        float n=w>26.?8.:w>=20.?6.:w>=14.?4.:3.;
        float pitch=(w-2.)/n;
        float keys=roadJoint(x-.76*pitch,pitch,pitch*.249,aa.x)*
                   roadBand(x-w*.5,.5*w-.53*pitch,aa.x);
        paint=max(paint,keys*roadBand(t-20.,14.,aa.y));
        if(shift>0.)paint=max(paint,roadBand(t-.91,.91,aa.y));
    }
    if(t>32. && t<100. && x<12. && aa.y<12.){
        float size=clamp(w/17.,.58,1.);
        int letter=signCode>>6;
        bool suffix=letter>0 && t<65.;
        float centre=suffix ? .0 : (q.x<0.?-4.42:4.42)*size;
        int num=signCode&63;
        int digit=suffix ? 9+letter : q.x<0. ? num/10 : num%10;
        float along=!suffix && letter>0 ? 78. : 54.;
        vec2 scale=vec2(5.93,9.08)*size;
        vec2 box=(vec2(q.x,t)-vec2(centre,along))/scale;
        paint=max(paint,runwayFigure(digit,box,aa/scale));
    }
    if(t>first-aa.y)
        paint=max(paint,roadBand(x,major?.43:.23,aa.x)*roadJoint(t-first-15.,61.,15.,aa.y));
    if(major && t<min(970.,r.section.x-45.)+aa.y){
        // Aiming blocks and progressively fewer pairs in the touchdown zone.
        float offset=min(w*.59,12.9);
        paint=max(paint,roadBox(vec2(x-offset,t-323.),vec2(3.,22.5),aa));
        float mark=round(t/150.);
        if(mark>0. && mark<=6. && mark!=2.) {
            float bars=mark<3.?3.:mark<5.?2.:1.;
            float d=x-offset;
            float stripe=roadJoint(d-(bars-1.)*1.55,3.1,.83,aa.x)*roadBand(d,bars*1.55,aa.x);
            paint=max(paint,stripe*roadBand(t-mark*150.-11.,11.,aa.y));
        }
    }
    return paint;
}

void runwaySurface(vec2 angle,vec2 dx,vec2 dy,vec3 ray,float h,float dist,float transmission,
                   inout vec3 surface,inout float water,inout float gloss) {
    uint mask=runwayMask(angle);
    if (mask==0u)return;
    int best=-1;
    float edge=76.;
    vec2 q=vec2(.0);
    while(mask!=0u){
        int index=findLSB(mask);
        Runway candidate=runways[index];
        vec2 at=runwayPoint(candidate,angle);
        float e=runwayEdge(candidate,at);
        if(e<edge){
            edge=e;
            best=index;
            q=at;
        }
        mask&=mask-1u;
    }
    if (best<0)return;
    Runway r=runways[best];
    vec2 dir=r.track.zw;
    vec2 side=vec2(-dir.y,dir.x);
    vec2 aa=vec2(roadAA(side,dx,dy),roadAA(dir,dx,dy));
    float pixel=max(aa.x,aa.y);
    float strength=(1.-smoothstep(17600.,27400.,dist))*(1.-smoothstep(14.,60.,abs(h-runwayDatum(r,q.y))));
    if (strength<=.001)return;
    float shoulder=roadBox(q,r.section.yx+vec2(6.,4.),aa);
    float field=1.-smoothstep(23.,67.,edge);
    float runway=roadBox(q,r.section.yx,aa);
    float snow=snowfall();
    float wet=weatherRain();
    float grain=lattice(q*.081).x;
    float lawn=lattice(q*vec2(.17,.034)).x;
    vec3 normal=normalize(vec3(-dir.x*r.section.w,1.,-dir.y*r.section.w));
    float large=clamp(q.y/(2.*r.section.x)+.5,.0,1.);
    float end=q.y<0.?r.section.x+q.y-r.marking.x:r.section.x-q.y-r.marking.y;
    float tyre=abs(abs(q.x)-4.3);
    float lane=exp(-tyre*tyre*.13)+.22*exp(-q.x*q.x*.16);
    float touch=smoothstep(100.,315.,end)*(1.-smoothstep(410.,1190.,end));
    float rubber=clamp(lane*(.16+.73*touch),0.,1.);
    float strips=lattice(q*vec2(2.81,.026)).x*(1.-smoothstep(.45,2.5,aa.x));
    float paint=runwayMarkings(r,q,aa);
    float concrete=float((int(r.marking.w)&131072)!=0);
    vec3 base=mix(vec3(.102,.099,.092),vec3(.233,.219,.193),concrete);
    float joint=roadJoint(q.x,6.08,.018,aa.x);
    joint=max(joint,roadJoint(q.y,6.08,.019*concrete,aa.y));
    vec2 slope=vec2(.0);
    if (pixel<2. && hasScans()) {
        float detail=1.-smoothstep(.18,2.,pixel);
        SurfaceScan scan=detailScan(concrete>.5?concreteScan:asphaltScan,q/6.27,pixel*.20);
        base*=mix(vec3(1.),scan.color,.57*detail);
        slope=scan.slope*detail;
        paint*=clamp(.86+.23*grain+.17*lattice(q*2.3).x,.35,1.);
    }
    float slab=hash12(mod(floor(q/6.08),512.))-.5;
    base*=1.+.16*grain+.1*strips+.13*slab*concrete-.38*joint;
    float groove=roadJoint(q.y,.038,.003,aa.y);
    base*=1.-.24*groove;
    base=mix(base,vec3(.72,.711,.656),paint);
    base*=1.-rubber*(.63+.46*strips+.22*grain);
    base=mix(vec3(.068,.065,.06)*(1.+.32*grain),base,runway);
    base=mix(base,vec3(.66,.68,.70),snow*(.15+.26*smoothstep(6.,21.,abs(q.x))));
    normal.xz+=.23*(slope.x*side+slope.y*dir);
    normal=normalize(normal);
    vec3 sky=surfaceSky(h,ray.xz*dist)*vec3(1.39,1.22,1.);
    vec3 beam=beamLight(h*.001)*transmission;
    vec3 light=sky+beam*max(0.,dot(normal,beamDirection()));
    vec3 pavement=base*light*(1.-.52*wet);
    if(wet>.01 && pixel<14.) {
        vec3 R=reflect(ray,normalize(mix(vec3(0.,1.,0.),normal,.33)));
        float fresnel=.035+.69*pow(1.-clamp(-dot(ray,normal),.0,1.),5.);
        vec4 clear=skyReflection(R,.078,2.);
        vec4 cloud=skyReflection(R,.078,1.)*weatherVisibility();
        vec3 source=clear.rgb*(1.-cloud.a)+cloud.rgb;
        source+=beam*pow(max(.0,dot(R,beamDirection())),132.)*2.1;
        pavement=mix(pavement,source,wet*fresnel*(.74+.41*grain));
        gloss=max(gloss,wet*shoulder);
    }
    // Short cut grass and the graded verge also suppress unresolved
    // orange city pools on the runway. Keep mapped taxiways at its edge.
    vec3 grass=mix(vec3(.133,.143,.054),vec3(.54,.57,.61),snow);
    grass*=light*(.94+.21*lawn+.05*sin(large*155.));
    float verge=field*mix(.81,.38,1.-water);
    vec3 result=mix(surface,grass,verge);
    result=mix(result,pavement,shoulder);
    surface=mix(surface,result,strength);
    water*=1.-max(shoulder,field)*strength;
}
#endif
