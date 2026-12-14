#ifndef FROG_OCEAN_COLOUR
#define FROG_OCEAN_COLOUR
#include "repeat.glsl"
layout(set = 0, binding = 57) uniform texture2DArray waterAtlas;

bool measuredOcean() {
    return textureSize(sampler2DArray(waterAtlas,repeatLinear),0).x > 1;
}

// Each quadrant holds log2 changes around the annual mean. Clamp inside
// the quadrants at both mip levels. The observations span the dateline,
// so the two texels there are blended explicitly when crossing it.
vec3 seasonalSea(vec2 uv, float quarter, float mip) {
    vec2 cell = mod(floor(quarter * vec2(1.,.5)),2.);
    vec2 edge = exp2(ceil(mip)) / vec2(4096.,2048.);
    vec2 coord = clamp(uv,edge,1.-edge);
    vec3 value = textureLod(sampler2DArray(waterAtlas,repeatLinear),vec3(.5*(coord+cell),1.),mip).rgb;
    float seam = abs(uv.x - coord.x);
    if (seam>0.) {
        coord.x=1.-coord.x;
        vec3 other = textureLod(sampler2DArray(waterAtlas,repeatLinear),vec3(.5*(coord+cell),1.),mip).rgb;
        value=mix(value,other,.5*seam/edge.x);
    }
    return (value-.5)*2.5;
}

// Annual OC-CCI reflectance integrated over three broad spectral bands.
// Convert the directional ratio (per steradian) to a diffuse return. A
// single calibration maps the bands into this camera's working primaries.
// The fourth channel stores log2(1 + bathymetric depth) divided by 13.
vec4 waterColumn(vec2 uv, float mip) {
    uv.x=fract(uv.x);
    float edge=exp2(ceil(mip))/4096.;
    uv.y=clamp(uv.y,edge,1.-edge);
    vec4 chart=textureLod(sampler2DArray(waterAtlas,repeatLinear),vec3(uv,0.),mip);
    vec3 rrs=chart.rgb*chart.rgb*.052;
    if (frame.season.y>0. && mip<6.) {
        float quarter=(frame.season.x-16.)*(4./365.25);
        float level=max(0.,mip-1.);
        vec3 a=seasonalSea(uv,quarter,level);
        vec3 b=seasonalSea(uv,quarter+1.,level);
        rrs*=exp2(mix(a,b,fract(quarter))*(1.-smoothstep(3.,6.,mip)));
    }
    // A broad camera green response overlaps the cyan band offshore.
    // Keep the narrower green peak in sediment-rich estuaries subdued.
    float clear=smoothstep(.0,.005,rrs.b-rrs.g);
    rrs.g=mix(.91*rrs.g,rrs.g+.082*rrs.b,clear);
    rrs.rb*=mix(vec2(1.13,1.07),vec2(.81,1.21),clear);
    return vec4(rrs*PI*vec3(1.76,1.90,2.04),exp2(13.*chart.a)-1.);
}

// EOX Sentinel imagery resolves bottom detail that no global depth grid
// contains. Preserve local optical contrast of submerged banks and shoals
// while rejecting white clouds, dry ground and dark open-water seams.
float shallowSignal(vec3 photo) {
    float clear = smoothstep(.031,.30,photo.g-.39*photo.b-.18*photo.r);
    float colour = smoothstep(.008,.093,min(photo.g,photo.b)-photo.r);
    return clear*colour;
}
// A pale bank may be mixed with deep water within one 10 km ocean
// texel. The red deficit is useful even where the green brightness
// alone cannot separate a dark channel from shoaling water.
float marineSignal(vec3 photo) {
    float colour = min(photo.b,photo.g) - photo.r;
    float clarity = photo.b - .33 * photo.g;
    return smoothstep(.009,.046,colour) * smoothstep(.006,.033,clarity);
}
vec3 marineAlbedo(vec4 column, vec3 photo, float detail, float drift) {
    float sand = shallowSignal(photo) * detail;
    float coast = 1.-smoothstep(20.,220.,column.w);
    float green = smoothstep(.04,.12,photo.g) * smoothstep(.005,.056,photo.b-photo.r);
    float shoal = max(sand,green*detail*(.21+.43*coast));
    vec3 water = column.rgb * (1.+(.085+.13*coast)*drift);
    // Resolve narrow, dark channels cut across light carbonate banks.
    // The satellite's cyan passband spans the camera green and blue.
    // Do not apply the clear-water model to brown, optically thick bays.
    float clear = smoothstep(.010,.065,column.b - .55 * column.g);
    float contrast = smoothstep(.042,.126,column.b) * clear;
    float blue = smoothstep(.008,.026,photo.b-photo.r);
    float sea = detail * blue * (1.-smoothstep(.015,.084,photo.r));
    float gulf = contrast * sea;
    vec3 background = min(water,vec3(.0019,.016,.074));
    water = mix(water,background,gulf);
    vec3 bed = vec3(.57 * photo.r + .027 * photo.g,
                    .43 * photo.g + .062 * photo.b,
                    .43 * photo.b + .165 * photo.g);
    bed = min(bed,vec3(.29,.445,.456)) + vec3(.002,.006,.014);
    vec3 signal = max(water,bed);
    float detailReturn = marineSignal(photo)*detail;
    float weight = max(shoal,detailReturn*(.41+.54*max(sand,gulf)));
    return mix(water,signal,weight);
}
#endif
