#ifndef FROG_STREET_LIGHTS
#define FROG_STREET_LIGHTS
#include "sign_colors.glsl"
struct Lamp {
    vec4 sphere;
    vec4 color;
    vec4 beam;
};
layout(set=0,binding=36,std430) readonly buffer Lighting {
    vec4 bounds;
    uint cells[8192];
    Lamp lamps[512];
} lighting;

// Evaluate one six-metre cell. Each lamp has a finite range. A pair of
// lenses follows the car's attitude and is visible only in its own beam.
// Ground gloss uses a wider longitudinal lobe at low grazing incidence.
vec3 localLight(vec3 p,vec3 n,vec3 ray,float wet,float gloss,vec3 base){
    if(lighting.bounds.w==0.) return vec3(0.);
    ivec2 cell=ivec2(floor((p.xz-lighting.bounds.xy)*lighting.bounds.z));
    if(any(lessThan(cell,ivec2(0))) || any(greaterThanEqual(cell,ivec2(32))))return vec3(0.);
    int offset=(cell.y*32+cell.x)*8;
    vec3 specDir=reflect(ray,n);
    vec3 sum=vec3(0.);
    float grazing=clamp(1.-abs(dot(n,ray)),0.,1.);
    float fresnel=.058+.61*pow(grazing,4.);
    for(int i=0;i<8;i++){
        uint index=lighting.cells[offset+i];
        if(index==0u)break;
        Lamp light=lighting.lamps[index-1u];
        vec3 delta=light.sphere.xyz-p;
        float d2=dot(delta,delta);
        float window=max(.0,1.-d2/(light.sphere.w*light.sphere.w));
        if(window<=0. || d2<.001)continue;
        float inv=inversesqrt(d2);
        float d=d2*inv;
        vec3 l=delta*inv;
        int kind=int(light.beam.z);
        float direct=dot(n,l);
        if(direct<=0.)continue;
        float facing=dot(-l.xz,light.beam.xy);
        float cone=1.;
        if(kind==1)cone=smoothstep(.66,.934,facing)*(1.-smoothstep(.12,.43,l.y));
        if(kind==2)cone=smoothstep(-.04,.7,facing);
        if(kind>=4)cone=smoothstep(-.035,.37,facing);
        if(cone<.002)continue;
        float w=light.color.w;
        float size=max(.15,w);
        float luminous=kind==0?8.:kind==1?12.:kind==2?1.1:kind==3?1.7:kind==4?4.:19.;
        float attenuation=luminous/(1.6+d2+.56*size*size);
        vec3 radiance=light.color.rgb*(cone*window*window);
        if(kind==5)radiance*=signColor(uint(light.beam.w))*vec3(1.,1.65,2.68);
        vec3 diffuse=base*(direct*attenuation);
        // Finite light sources form streaks where the light, lens and
        // receiver align. The lateral width varies with source size.
        float width=clamp(w*inv,.0,.51);
        float side=dot(specDir.xz,vec2(-l.z,l.x));
        float skew=abs(specDir.y-l.y);
        float spread=.018+.042*wet+.46*width;
        float transverse=1./(1.+side*side/(spread*spread));
        float parallel=1./(1.+skew*skew/(.014+.052*wet+.51*width*width));
        float visible=smoothstep(.1,.83,dot(specDir,l));
        float power=gloss*fresnel*(.072+.92*wet)*visible*transverse*transverse*parallel;
        float polished=power*min(1.,width*23.+.026);
        sum+=radiance*(diffuse+polished);
    }
    return sum;
}
#endif
