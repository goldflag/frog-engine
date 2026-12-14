#ifndef FROG_SHOP_LETTERS
#define FROG_SHOP_LETTERS
#include "shop_font.glsl"
#include "sign_colors.glsl"

// Generic shop fascias. Read the same signed distance font used for the
// instrument labels. Each pair packs up to seven ASCII letters and a count.
float lettering(vec2 p, uint choice, vec2 size, float texel, bool vertical){
    uvec4 pair=shop.words[choice>>1u];
    uvec2 word=(choice&1u)==0u ? pair.xy : pair.zw;
    float count=float(word.y>>24u);
    float run=vertical?size.y:size.x;
    float width=vertical?size.x:size.y;
    float em=min(1.18*width,1.71*run/count);
    vec2 point=p*size/max(.001,em);
    float u=(vertical?point.y:point.x)+.5*count;
    float v=vertical?point.x:point.y;
    if (abs(v)>.50 || u<0. || u>=count || texel>em)return 0.;
    uint i=uint(u);
    uint c=(word[i/4u]>>((i%4u)*8u))&255u;
    uint cell=c-32u;
    vec2 q=vec2(fract(u)-.5,v);
    if(vertical)q=q.yx;
    float shift=c==73u?15.:c==77u?28.:23.;
    vec2 start=64.*vec2(cell%16u,cell/16u);
    vec2 at=start+vec2(shift,29.)+q*39.;
    float sdf=textureLod(shopFont,at/vec2(1024.,512.),0.).r-.47;
    float aa=clamp(1.78*texel/em,.036,.5);
    return smoothstep(-aa,aa,sdf)*(1.-smoothstep(.23,.86,texel/em));
}

// Original centre-line lettering for the small katakana street signs. Each
// stroke stores its two endpoints on a 16 by 16 grid in four nibbles.
float kana(vec2 st, uint word, float pixel, bool vertical, vec2 halfSize) {
    uint packed=tableLane(shop.names[word>>2u],word&3u);
    float count=(packed>>24u)==255u?3.:4.;
    float run=vertical?halfSize.y:halfSize.x;
    float width=vertical?halfSize.x:halfSize.y;
    float em=min(1.55*width,1.78*run/count);
    vec2 point=st*halfSize/max(.01,em);
    if(vertical)point=point.yx;
    point.x+=.5*count;
    if(point.x<0. || point.x>=count || abs(point.y)>.53 || pixel>.54*em)return 0.;
    uint glyph=(packed>>(8u*uint(point.x)))&255u;
    vec2 p=vec2(fract(point.x)-.5,point.y);
    if(vertical && glyph!=14u)p=p.yx;
    p=p*16.+7.5;
    uvec4 strokes=shop.strokes[glyph];
    float d2=16.;
    for(uint i=0u;i<8u;++i){
        uint code=(strokes[i/2u]>>((i&1u)*16u))&65535u;
        if(code==0u)break;
        vec2 a=vec2(code>>12u,(code>>8u)&15u);
        vec2 b=vec2((code>>4u)&15u,code&15u);
        vec2 v=b-a;
        vec2 q=p-a-v*clamp(dot(p-a,v)/dot(v,v),0.,1.);
        d2=min(d2,dot(q,q));
    }
    float aa=clamp(10.*pixel/em,.08,1.9);
    return (1.-smoothstep(.85-aa,.85+aa,sqrt(d2)))*(1.-smoothstep(.21,.5,pixel/em));
}

#endif
