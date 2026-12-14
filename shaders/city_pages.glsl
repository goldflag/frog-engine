#ifndef FROG_CITY_PAGES
#define FROG_CITY_PAGES
// Matches CityMap and the per-page limits in vector_tile.hpp.
const uint cityBuildings=16384u,cityPoints=98304u,cityIndices=245760u,cityTrees=32768u;
layout(set=0,binding=34,std140) uniform CityPages {
    uvec4 offsets;
    vec4 transform[80];
    uvec4 counts[80];
    vec4 detail[48];
    uvec4 grid[16];
    uvec4 geometry;
    vec4 water;
    vec4 landmarks[128];
    vec4 lakeLevels[256];
    vec4 reflection;
    uvec4 lakeColors[256];
    vec4 apron;
} atlas;
const uint distantStart=32u*cityBuildings,distantLimit=2048u;
uint buildingPage(uint index){
    return index<distantStart?index/cityBuildings:32u+(index-distantStart)/distantLimit;
}
vec2 pagePosition(vec2 p,uint slot) {
    vec4 transform=atlas.transform[slot];
    return transform.xy+p*vec2(transform.z,1.);
}
const uint missingPage=32u;
uint vectorPage(vec2 mt) {
    ivec2 key=2*ivec2(frame.mercator.xy)+ivec2(floor(mt));
    key.x=key.x&16383;
    uint grid=uint((key.y&7)*8+(key.x&7));
    uint id=tableLane(atlas.grid[grid>>2u],grid&3u);
    if(id==0u)return missingPage;
    uint slot=id-1u;
    return any(notEqual(uvec2(key),atlas.counts[slot].xy))?missingPage:slot;
}
// Exact edge and corner agreement with a partially resident city chart.
// The upper bits of colour slot 0 encode missing coverage in W E N S
// order (4 bits each) then NW NE SW SE (3 bits). Bit 0 flags salt water.
float groundCoverage(uint slot, vec2 uv) {
    float center = atlas.transform[slot].w;
    uint bits = atlas.lakeColors[slot*8u].x >> 1u;
    if (bits == 0u)
        return center;
    vec2 f = smoothstep(vec2(0.), vec2(.14), min(uv,1.-uv));
    uint x = uv.x < .5 ? 0u : 1u, y = uv.y < .5 ? 0u : 1u;
    float horizontal = 1. - float((bits >> (4u*x)) & 15u)/15.;
    float vertical = 1. - float((bits >> (8u+4u*y)) & 15u)/15.;
    float corner = 1. - float((bits >> (16u+3u*(x+2u*y))) & 7u)/7.;
    return mix(mix(corner,vertical,f.x),mix(horizontal,center,f.x),f.y);
}
#endif
