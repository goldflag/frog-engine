#ifndef FROG_RUNWAY_LIGHTS
#define FROG_RUNWAY_LIGHTS
#include "airfields.glsl"

// Directional low-profile fixtures along and across the graded strip.
// Role and location come from airfieldLights. Direction reverses with
// the camera for two-way centreline, end and threshold lamps.
void runwayLight() {
    gl_Position = vec4(0.,0.,-1.,1.);
    tint = vec3(0.);
    Runway r=runways[int(source.w)-2048];
    float t=source.y;
    vec2 axis=r.track.zw;
    vec2 metres=r.track.xy+axis*t+source.x*vec2(-axis.y,axis.x);
    vec2 angle=metres/vec2(r.marking.z,6371000.);
    float parallel = frame.globe.x*(1.-.5*angle.y*angle.y) + frame.globe.y*angle.y;
    vec2 offset=6371000.*vec2(angle.x*(1.-angle.x*angle.x/6.)*parallel,
                            angle.y*(1.-angle.y*angle.y/6.)-.5*frame.globe.y*parallel*angle.x*angle.x);
    vec3 n=groundNormal(offset);
    int role=int(source.z);
    float dist=length(vec3(offset,frame.eye.y-r.section.z));
    if(dist>=26300.)return;
    float h=terrainHeight(offset,angle,chartLocation(angle));
    float target=runwayDatum(r,t);
    if(abs(target-h)>36.)return;
    float rise=role>=6 ? max(h+.75,target+1.4) : h+(role==0?.41:.113);
    // The flare remains above the coarse triangle mesh on a long final.
    rise+=min(3.6,dist*.00025);
    if (mirrorPass)
        rise=2.*atlas.reflection.x-rise;
    float dip=dot(offset,offset)*frame.world.y/(1.+n.y);
    vec3 relative=vec3(offset.x,-dip-frame.eye.y,offset.y)+rise*n;
    vec4 clip=frame.viewProj*vec4(relative,1.);
    if(mirrorPass)clip=mirrorClip(clip);
    if(clip.w<.3 || any(greaterThan(abs(clip.xy),vec2(1.4)*clip.w)))return;
    float along=dot(offset,axis)/max(.1,dist);
    float lane=along>0. ? r.section.x-r.marking.y-t : t+r.section.x-r.marking.x;
    float direct=smoothstep(.78,.998,abs(along));
    float front=(role==3 || role==6) ? along : -along;
    const vec3 red=vec3(1.,.013,.003);
    const vec3 white=vec3(1.,.871,.63);
    vec3 lamp=white;
    float gain=.133+.48*direct;
    if(role==0) {
        if (lane<min(610.,r.section.x))
            lamp=vec3(1.,.385,.023);
    } else if (role<=2) {
        if (lane<305. || (role==2 && lane<914.))
            lamp=red;
        gain*=.48;
    } else if(role<=4) {
        lamp=front>0.?vec3(.016,1.,.27):red;
        gain=.16+.59*direct;
    } else if(role==5) {
        gain*=.49;
    } else {
        gain=.938*smoothstep(.69,.989,front);
    }
    float dusk=1.-smoothstep(-.12,.025,frame.sun.y);
    float extinction=exp(-dist*(.000067+.0016*(frame.weather.w*frame.stream.w)));
    float pixel=2.*frame.upTan.w*clip.w/frame.viewport.y;
    // Limit integrated energy when many fixtures fall inside the
    // same pixel on a long final. Preserve a resolved lamp nearby.
    float aperture=inversesqrt(1.+.064*pixel*pixel);
    float separation=role==0 ? 60. : role<=2 ? 15. : role==5 ? 37. : role>=6 ? 30. : 5.;
    float projected=separation*sqrt(max(.0001,1.-along*along))/max(pixel,.01);
    if(role!=3 && role!=4)gain*=.085+.915*smoothstep(.16,2.36,projected);
    float exposure=gain*dusk*extinction*(1.-smoothstep(17200.,26300.,dist));
    tint=lamp * exposure * aperture*aperture;
    float size=3.17+min(17.,.13/max(.001,pixel));
    clip.xy+=uv*size*(2./frame.viewport.xy)*clip.w;
    gl_Position=clip;
}
#endif
