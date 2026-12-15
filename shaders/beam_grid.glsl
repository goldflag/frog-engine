#ifndef FROG_BEAM_GRID
#define FROG_BEAM_GRID

// Camera-relative tangent planes, in metres. Two more fields of
// 192 by 192 sun columns fit below the uplift and irradiance maps.
const float lightMapSpan = 24576.;
const float middleBeamSpan = 61440.;
const float outerBeamSpan = 172032.;

// The long-range cascades are sparse compared to the size of a cloud
// shadow in an aerial view. Sample the visible ground in perspective
// as well. Move this lattice across a frozen exposure.
float groundBeamWeight() {
    return smoothstep(3200.,9500.,frame.eye.y);
}
vec2 groundBeamShift() {
    return frame.metering.z > 0. ? frame.sampleInfo.xy : vec2(0.);
}

// Snap each lattice to advected Mercator coordinates. An integral number
// of samples per map tile makes the phase periodic even across a tile
// boundary. Only a sub-texel displacement enters the local projection.
vec2 beamPhase(float span) {
    float pitch = span / (span == lightMapSpan ? 384. : 192.);
    float cells = max(1., round(4891.97*frame.globe.x/pitch));
    return (fract(frame.mercator.zw*cells - cloudTravel()/pitch) - .5)*pitch;
}
vec3 beamCoords(vec2 point, float span) {
    vec2 uv = (point + beamPhase(span)) / span;
    if (span == lightMapSpan)
        return vec3(.5+uv,0.);
    vec2 centre = vec2(span == middleBeamSpan ? .25 : .75,.75);
    return vec3(centre+.5*uv,6.);
}

// Interior tiles never filter into the adjacent slice of the atlas.
// readBeam uses a sampler for surfaces and image loads in compute.
vec4 readBeam(vec3 uv);
vec4 beamColumn(vec2 point, float radius) {
    vec4 column = vec4(0.);
    if (radius < .49*lightMapSpan)
        column = readBeam(beamCoords(point,lightMapSpan));
    if (radius > .35*lightMapSpan && radius < .49*middleBeamSpan)
        column = mix(column,readBeam(beamCoords(point,middleBeamSpan)),
                     smoothstep(.35*lightMapSpan,.49*lightMapSpan,radius));
    if (radius > .35*middleBeamSpan && radius < .49*outerBeamSpan)
        column = mix(column,readBeam(beamCoords(point,outerBeamSpan)),
                     smoothstep(.35*middleBeamSpan,.49*middleBeamSpan,radius));
    return column;
}
#endif
