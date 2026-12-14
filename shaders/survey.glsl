#ifndef FROG_SURVEY
#define FROG_SURVEY
#include "district.glsl"

layout(set=0,binding=52) uniform texture2D highSurvey;

vec2 surveyUV(vec2 p) {
    return (p-frame.survey.xy)*frame.survey.z;
}
bool inSurvey(vec2 uv) {
    return min(uv.x,uv.y) > 0. && max(uv.x,uv.y) < 1.;
}
// Height in metres, signed distance in metres (positive offshore),
// hemispherical sky visibility and confidence in the local survey.
vec4 surveyAt(vec2 uv, float lod) {
    vec4 field=textureLod(sampler2D(highSurvey,bayLinear),uv,lod);
    return vec4(field.x*frame.survey.w,field.y*128.-48.,field.zw);
}
float surveyLevel(float dist) {
    return max(.0,log2(max(1.,dist)/426.));
}
float surveyHeight(vec2 p, float dist, float base) {
    vec2 uv=surveyUV(p);
    if (!inSurvey(uv))
        return base;
    vec4 field=surveyAt(uv, surveyLevel(dist));
    return mix(base,field.x,field.w);
}
vec3 exposedShore(vec3 shore, vec4 field) {
    // Resolve water channels the coarser chart misses. Keep the long
    // incoming wave train and the offshore approach to the beach.
    float a=field.w*(1.-smoothstep(16.,46.,field.y));
    vec2 bed=vec2(field.y,max(0.,field.y*.18));
    return vec3(mix(shore.xy,bed,a),max(shore.z,.74*a));
}
#endif
