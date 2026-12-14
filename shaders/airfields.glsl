#ifndef FROG_AIRFIELDS
#define FROG_AIRFIELDS
#include "pages.glsl"

// A conservative 16x16 grid stores one bit for each nearby strip. Avoid
// looping over unrelated runways in the terrain, tree and grass passes.
uint runwayMask(vec2 angle) {
    vec2 metre = angle * vec2(6371000.*frame.globe.x,6371000.);
    ivec2 c = ivec2(floor(metre/4500.))+8;
    if (any(lessThan(c,ivec2(0))) || any(greaterThan(c,ivec2(15))))
        return 0u;
    return tableLane(runwayCells[c.y*4+(c.x>>2)],uint(c.x)&3u);
}
vec2 runwayPoint(Runway r,vec2 angle) {
    vec2 d = angle * vec2(r.marking.z,6371000.) - r.track.xy;
    return vec2(dot(d,vec2(-r.track.w,r.track.z)),dot(d,r.track.zw));
}
float runwayEdge(Runway r,vec2 p) {
    vec2 edge = abs(p) - r.section.yx;
    return max(edge.x,edge.y);
}
bool onPavement(vec2 angle,float margin) {
    uint mask = runwayMask(angle);
    while (mask!=0u) {
        Runway r = runways[findLSB(mask)];
        if (runwayEdge(r,runwayPoint(r,angle))<margin)
            return true;
        mask &= mask-1u;
    }
    return false;
}
float runwayDatum(Runway r,float t) {
    return r.section.z + r.section.w * clamp(t,-r.section.x,r.section.x);
}
// Matches Airfields::height, including the crossing of two graded strips.
float gradedHeight(vec2 angle,float dist,float h) {
    if (dist>=27400.)return h;
    uint mask=runwayMask(angle);
    float weight=0.,sum=0.,total=0.;
    while(mask!=0u) {
        Runway r=runways[findLSB(mask)];
        vec2 p=runwayPoint(r,angle);
        float edge=runwayEdge(r,p);
        float target=runwayDatum(r,p.y);
        float a=(1.-smoothstep(7.,88.,edge))*(1.-smoothstep(58.,146.,abs(h-target)));
        sum+=target*a*a;
        total+=a*a;
        weight=max(weight,a);
        mask &= mask-1u;
    }
    return total>.00001 ? mix(h,sum/total,weight*(1.-smoothstep(17600.,27400.,dist))) : h;
}
#endif
