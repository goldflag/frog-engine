#version 450
#extension GL_GOOGLE_include_directive : require
#include "terrain_height.glsl"
layout(location = 0) out vec3 origin;
layout(location = 1) flat out vec3 normal;
layout(location = 2) out vec3 uv;
layout(location = 3) flat out uvec3 style;
void main() {
    vec2 tile = vec2(gl_InstanceIndex % 4, gl_InstanceIndex / 4);
    vec2 cell = vec2(gl_VertexIndex % 65, gl_VertexIndex / 65);
    vec2 grid=tile*64.+cell-128.;
    normal = vec3(0., 1., 0.);
    uv = vec3(0.);
    if(frame.site.w==4.){
        // Resolve a close bank in metres. Stretch the outer cells as
        // they approach the distant shore, out to just beyond 1 km.
        vec2 offset=grid*(.84+.00049*grid*grid);
        vec2 angle=angularDelta(groundNormal(offset));
        float h=terrainHeight(offset,angle,chartLocation(angle));
        vec2 p=frame.site.xy+angle*vec2(frame.site.z,6371000.);
        origin=vec3(p.x,h,p.y);
        style=uvec3(0u,0u,0x42414e4bu); // BANK, separate from landmark finishes
        uv=vec3(angle,0.);
    } else {
        vec2 p=grid*(baySpan/256.);
        origin=vec3(p.x,bayHeight(p,2.),p.y);
        style=uvec3(0u,0u,20u);
    }
    vec3 image=vec3(origin.x,2.*atlas.reflection.x-origin.y,origin.z);
    gl_Position=mirrorClip(frame.viewProj*vec4(relativePoint(image),1.));
}
