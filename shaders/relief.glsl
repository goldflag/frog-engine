#ifndef FROG_RELIEF
#define FROG_RELIEF
#include "relief_grid.glsl"

// Each cascade carries a height difference on its own terrain. A tree,
// a wall or a protruding crest can rise out of the shadow. Sample the
// distant silhouette even near the eye when the blocker is far away.
vec2 reliefVisibility(vec2 p,float height) {
    if(frame.season.w<=0.)return vec2(1.);
    mat2 axes=reliefAxes();
    vec2 at=p*axes;
    float h=height-.5*frame.world.y*dot(p,p);
    vec2 lit=vec2(1.);
    for(int layer=0;layer<2;layer++) {
        float pitch=reliefPitch(layer);
        vec2 uv=(at/pitch+reliefPhase(axes,pitch))/384.;
        float edge=1.-smoothstep(.37,.495,max(abs(uv.x),abs(uv.y)));
        if(edge<=0.)continue;
        vec4 data=weatherLighting(vec3(.5+uv,float(layer+4)));
        float above=max(.0,h-data.y-.17*pitch);
        float blur=.11*pitch+.0047*data.z;
        float beam=smoothstep(-blur,blur,above+.15*pitch-data.x);
        float sky=mix(data.w,1.,smoothstep(12.,1250.,above));
        if(layer==1) {
            float blend=smoothstep(1610.,2320.,max(abs(at.x),abs(at.y)));
            beam=mix(1.,beam,max(blend,smoothstep(1080.,2210.,data.z)));
            sky=mix(1.,sky,.39+.61*blend);
        }
        lit=min(lit,mix(vec2(1.),vec2(beam,sky),edge));
    }
    return mix(vec2(1.),lit,frame.season.w);
}
#endif
