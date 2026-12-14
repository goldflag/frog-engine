#ifndef FROG_ALPINE_SNOW
#define FROG_ALPINE_SNOW

// A dated camera follows an approximate seasonal snow line. Exposed rock
// loses snow first. Cool gullies hold it lower than sun-facing ribs.
// Keep this high enough to leave roads and crops to the weather model.
float seasonalSnow(float h, vec3 slope, vec3 up, float relief) {
    if (h < 840. || frame.season.y == 0.)
        return 0.;
    float lat = up.y * frame.globe.y - up.z * frame.globe.x;
    float pole = sign(lat);
    float day = mod(frame.season.x + (lat < 0. ? 182.625 : 0.), 365.25);
    float winter = 1. - smoothstep(84., 189., day) + smoothstep(257., 354., day);
    float belt = smoothstep(.30, .86, abs(lat));
    float summerLine = mix(5390., 3370., belt);
    float line = max(1060., summerLine - winter * mix(910., 2870., belt));
    float facing = (slope.z - up.z) * pole;
    float melt = smoothstep(94., 143., day) * (1. - smoothstep(155., 188., day));
    float deep = smoothstep(line + 123., line + 893., h);
    float scour = relief * (1. - .34 * deep);
    float height = h - 365. * facing - (1210. + 390. * melt) * scour;
    float cover = smoothstep(line - 258., line + 264., height);
    cover *= smoothstep(line - 650. - 400. * melt, line - 221., h);
    return smoothstep(840., 1180., h) * cover * smoothstep(.36, .81, dot(slope,up) - .46 * scour);
}

#endif
