#version 450
#extension GL_GOOGLE_include_directive : require
#include "atmosphere.glsl"
#include "district.glsl"
#include "bank_mask.glsl"
layout(location=0) out vec4 reflected;
void main(){
    vec4 mask=bankMask();
    if(point.y<atlas.reflection.x)discard;
    vec3 dye=traits.x==0.?vec3(.16,.15,.124):vec3(.071,.096,.039);
    float beam=max(.0,beamDirection().y)*sunTransmission(relativePoint(point));
    vec3 color=dye*(surfaceSky(point.y,relativePoint(point).xz)+beamLight(point.y*.001)*beam*.62);
    reflected=vec4(color*(.57+.81*mask.x),1.);
}
