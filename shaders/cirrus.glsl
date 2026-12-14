#ifndef FROG_CIRRUS
#define FROG_CIRRUS
#include "cloud_field.glsl"

// The large swath of supersaturated air and the fine ice trails advect
// together. Distort the crosswind coordinate before stretching the small
// scales. Curved tufts can then peel off a long trail without swimming
// through it when the camera turns. Coordinates are Earth-fixed km.
float iceTrails(vec3 p) {
    vec4 belt = vapor(p / 139.);
    vec4 curl = vapor(p.zxy / 48.);
    float wet = .49 * belt.r + .29 * curl.a + .22 * belt.g;
    float tuft = smoothstep(.39,.72,.65 * curl.a + .35 * belt.g);
    p += vec3(curl.gb - .46, belt.a - .5) * vec3(1.8, 1.8, 3.4);
    p.z += .79 * (curl.r - .5);
    vec4 head = vapor(p / vec3(27.,27.,19.));
    vec3 track = p + (.31 + .62 * tuft) * (head.arg - .50);
    track.z += (.13 + .41 * tuft) * (head.r - .5);
    vec4 veil = vapor(track / vec3(26.,26.,6.8));
    vec4 thread = vapor((track + .16 * (veil.arg - .5)) / vec3(11.,11.,1.63));
    vec4 silk = vapor(track / vec3(6.,6.,.58) + .059 * thread.arg);
    float lace = .28 * veil.r + .22 * veil.g + .21 * thread.r + .14 * thread.g + .15 * silk.r;
    float bank = smoothstep(.435,.72,.47 * wet + .36 * head.r + .17 * head.g);
    float ribbons = smoothstep(.413,.77,lace);
    float fall = smoothstep(.41,.71,.61 * veil.a + .39 * thread.r);
    float filaments = .043 + .68 * ribbons + .19 * fall + .09 * silk.g;
    float knot = smoothstep(.45,.72,.5 * head.r + .5 * veil.b);
    return bank * (filaments * (.75 + .36 * tuft) + .42 * tuft * knot);
}

// One optically thin ice shell. Both the resolved sky and the waterline
// reflection use this path. Low sunlight can still reach the ice after
// sunset on the ground, and the sunward edge scatters more light.
const vec2 iceHeights = vec2(9800.,11200.);
// Hand off the long crossing to the cloud buffer as a flight approaches
// the ice. Far below, shade the fine overhead strands at display resolution.
float iceVolume(float eyeHeight) {
    return smoothstep(6550., 9100., eyeHeight);
}

vec4 iceLayer(vec3 ray, float eyeHeight, bool volume, out float distanceM) {
    distanceM = 0.;
    if (cloudAmount() <= 0.)
        return vec4(0.);
    float r = 1. / frame.world.y;
    vec2 chord = layerChordAt(eyeHeight,ray.y,122000.,iceHeights);
    if (chord.y <= chord.x)
        return vec4(0.);
    float span = chord.y - chord.x;
    float crossing = volume ? smoothstep(1700., 6100., span) : 0.;
    float lengthM = mix(span, min(23800., span), crossing);
    distanceM = chord.x + .5 * lengthM;
    vec3 shell = vec3(0.,r + eyeHeight,0.) + ray * distanceM;
    float elevation = dot(shell,frame.sun.xyz) / (r + 10500.);
    shell.xz -= vec2(18., 3.) * frame.wind.w + cloudTravel();
    vec3 p = cloudField().eastUpSouth * shell * .001;
    float mass = iceTrails(p);
    if (crossing > 0.) {
        // Expand symmetrically over the visible slab. Limit the influence
        // of distant filaments on a ray running along the layer.
        vec3 stepKm = cloudField().eastUpSouth * ray * (.0002 * lengthM);
        float inner = iceTrails(p-stepKm) + iceTrails(p+stepKm);
        float outer = iceTrails(p-2.*stepKm) + iceTrails(p+2.*stepKm);
        mass = mix(mass, .24 * mass + .21 * inner + .17 * outer, crossing);
    }
    // During a crossing the slant path shrinks continuously on one
    // side of the eye and grows on the other. Bound long tangent rays
    // where a single sample cannot represent the whole ice layer.
    float path = lengthM / (iceHeights.y - iceHeights.x);
    float depth = .236 * mass * path * inversesqrt(1. + .18 * path * path);
    depth *= 1. - smoothstep(49000.,122000.,distanceM);
    float alignment = max(dot(ray,beamDirection()),.0);
    float phase = .32 + .14 * alignment + .46 * pow(alignment,12.);
    vec3 source = .51 * skyAt(elevation) + beamLightAt(10.5,dot(shell,beamDirection())/(r+10500.)) * phase;
    float medium = max(.0, eyeHeight * .0005 + 5.25);
    float halfSpan = .000289 * abs(eyeHeight - 10500.);
    vec2 column = (.0005 * distanceM) * (exp(-max(.0,medium-halfSpan) * invScale) +
                                         exp(-(medium+halfSpan) * invScale));
    float transmission = exp(-dot(extinction(column),vec3(.213,.715,.072)));
    float alpha = (1. - exp(-depth)) * transmission;
    return vec4(source * alpha,alpha);
}

vec3 cirrus(vec3 ray, float eyeHeight, vec3 sky) {
    float fine = 1. - iceVolume(eyeHeight);
    if (ray.y <= 0. || fine <= 0.)
        return sky;
    float distanceM;
    vec4 ice = iceLayer(ray,eyeHeight,false,distanceM) * (fine * cloudAmount() * (1. - clearAboveFog()));
    return sky * (1. - ice.a) + ice.rgb;
}

#endif
