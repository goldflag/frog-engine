#ifndef FROG_SEASTACK
#define FROG_SEASTACK
#include "materials.glsl"
#include "survey.glsl"

float rockShadow(vec2 uv, float h) {
    if (beamDirection().y <= .0)
        return 0.;
    float slope=beamDirection().y/max(.04,length(beamDirection().xz));
    if (slope > 4.)
        return 1.;
    vec2 dir=beamDirection().xz * (frame.survey.z/length(beamDirection().xz));
    float occ=0.;
    for(int i=0; i<11; ++i) {
        float d=.87*exp2(.67*float(i));
        float lod=max(.0,float(i)*.607-2.);
        float high=surveyAt(uv+dir*d,lod).x;
        occ=max(occ,(high-.31-h)/d-slope);
    }
    return 1.-smoothstep(.0,.103,occ);
}

// The upper surfaces are pale in the aerial imagery and photos. On
// wave-washed faces the wet zone darkens porous stone and catches the sky.
vec3 rockRadiance(vec2 p, float h, vec3 n, float footprint, float light,
                  float wet, float skyView, float guano) {
    vec3 q=vec3(p.x,h,p.y);
    vec2 bed=vec2(dot(p,vec2(.83,-.56)),h-dot(p,vec2(.37,.16)));
    vec3 knots=vapor(q*.083).rag-.5;
    vec3 grain=vapor(vec3(bed*.286, p.y*.071)+.21*knots).rag-.5;
    float rift=dot(knots,vec3(.58,.36,.61))+.38*grain.y;
    float cap=smoothstep(4.8,14.7,h+3.7*rift)*(1.-smoothstep(1.,3.,abs(rift)));
    float chalk=smoothstep(.58,.925,n.y+.48*rift+.37*grain.x+.19*cap)*(.21+.79*cap);
    vec3 base=mix(vec3(.043,.038,.034),vec3(.142,.133,.115),clamp(.41+rift+grain.z,.0,1.));
    base=mix(base,vec3(.47,.455,.409),chalk*guano);
    base*=mix(vec3(1.47,1.21,.95),vec3(1.),guano);
    // Subvertical joints and sedimentary bedding. Blend projections on
    // steep faces to avoid a stretched texture at the foot of a cliff.
    float crease=abs(fract(h*.68-dot(p,vec2(.046,.15))+.58*rift+.5)-.5);
    base*=1.-(1.-smoothstep(.03,.19+footprint*.45,crease))*.32*
               (1.-smoothstep(.16,.81,footprint));
    n=normalize(n+grain.xzy*(.51*(1.-smoothstep(.11,.79,footprint))));
    float tideline=1.-smoothstep(.43,4.6,h+1.5*rift+.69*grain.x);
    float moisture=max(wet*.69,tideline);
    base*=1.-.54*moisture;
    float sharp=1.-smoothstep(.06,.70,footprint);
    if (hasScans() && sharp>.0) {
        vec2 wall=abs(n.z)>abs(n.x)?vec2(p.x,-h):vec2(p.y,-h);
        SurfaceScan grit=detailScan(graniteScan,(n.y>.68?p:wall)/3.6,footprint/3.6);
        SurfaceScan ledge=detailScan(fellScan,bed/14.1,footprint/14.1);
        base*=mix(vec3(1.),grit.color*mix(vec3(1.),ledge.color,.47),.76*sharp);
        vec2 relief=grit.slope+.74*ledge.slope;
        n=normalize(n+vec3(relief.x,relief.y,-relief.x)*(.72*sharp));
    }
    float direct=max(.0,dot(n,beamDirection()))*light;
    vec3 sky=surfaceSky(h)*vec3(1.37,1.21,1.06);
    vec3 sun=beamLight(.001*h)*direct;
    vec3 radiance=base*(sky*(.11+1.13*skyView)+sun);
    return radiance + sky*(.057*moisture*skyView*n.y);
}

vec3 stackLight(vec2 p, vec4 field, float footprint, float light, float wet) {
    float lod=max(.0,log2(max(.5,footprint)*1.66));
    vec2 uv=surveyUV(p);
    float metres=.41*exp2(lod);
    vec2 e=vec2(metres*frame.survey.z,0.);
    vec2 slope=vec2(surveyAt(uv+e,lod).x-surveyAt(uv-e,lod).x,
                    surveyAt(uv+e.yx,lod).x-surveyAt(uv-e.yx,lod).x);
    vec3 n=normalize(vec3(-slope.x,2.*metres,-slope.y));
    return rockRadiance(p,field.x,n,footprint,light,wet,field.z,1.);
}
#endif
