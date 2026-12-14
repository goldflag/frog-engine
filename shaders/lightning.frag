#version 450
#extension GL_GOOGLE_include_directive : require
#include "color.glsl"
#include "repeat.glsl"
layout(binding=45) uniform texture2DArray cloudImage;
layout(location=0) flat in vec4 endpoints;
layout(location=1) flat in vec4 power;
layout(location=0) out vec4 color;

void main() {
    vec2 delta=endpoints.zw-endpoints.xy;
    float u=clamp(dot(gl_FragCoord.xy-endpoints.xy,delta)/max(.0001,dot(delta,delta)),0.,1.);
    float dist=length(gl_FragCoord.xy-endpoints.xy-u*delta);
    float rangeM=mix(power.z,power.w,u);
    float current=mix(power.x,power.y,u);
    float drop=exp(-rangeM*.000108);
    float footprint=clamp(frame.viewport.y*.0011,.82,2.7);
    float width=footprint*(.41+.43*sqrt(current));
    // A sub-pixel core illuminates a broader column of intervening rain.
    float core=exp(-dist*dist/(width*width));
    float envelope=exp(-dist/(1.89*footprint))*min(1.,length(delta)*.33/footprint);
    vec2 uv=(gl_FragCoord.xy-frame.sampleInfo.xy)/frame.viewport.xy;
    vec2 edge=.5/vec2(textureSize(sampler2DArray(cloudImage,repeatLinear),0).xy);
    uv=clamp(uv,edge,1.-edge);
    float cover=textureLod(sampler2DArray(cloudImage,repeatLinear),vec3(uv,0.),0.).a;
    float cloud=0.;
    if (cover>.01) {
        vec3 depth=textureLod(sampler2DArray(cloudImage,repeatLinear),vec3(uv,1.),0.).xyz*(1000./cover);
        cloud=cover*smoothstep(depth.x,max(depth.y,depth.x+65.),rangeM);
    }
    float elevation = frame.forwardTime.y + (uv.x*2.-1.)*frame.rightTan.y*frame.rightTan.w -
                      (uv.y*2.-1.)*frame.upTan.y*frame.upTan.w;
    vec2 slope = (2.*uv-1.) * vec2(frame.rightTan.w,frame.upTan.w);
    float height=frame.eye.y + elevation*rangeM*inversesqrt(1.+dot(slope,slope));
    float deck = frame.weather.y;
    // Thin scud can veil the channel even below the main cloud base.
    // Extinction increases rapidly once the stroke is inside the deck.
    float depth = smoothstep(.65*deck,deck+390.,height);
    float inside = smoothstep(deck-55.,deck+190.,frame.eye.y);
    float occlusion = cloud*(1.14+5.2*depth+2.*inside);
    vec3 channel=vec3(.96,.86,1.)*(4.2*core)+vec3(.86,.47,.79)*(.29*envelope);
    vec3 source=channel*frame.lightning.w*current*drop*exp(-occlusion);
    color=displayColor(source);
}
