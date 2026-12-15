#ifndef FROG_CIRRUS
#define FROG_CIRRUS
#include "cloud_field.glsl"

// Sample the humidity envelope before the streamwise shear. Different
// parts of a front support a diffuse veil, ice falling in thin streaks,
// or rows of little cellular heads. Use a tilted polar axis for the
// cross-stream coordinate. There is no longitude seam or pole singularity.
float iceTrails(vec3 p) {
    vec4 belt = vapor(p / 223.);
    vec4 curl = vapor(p.zxy / 57.);
    float wet = .54*belt.r + .22*belt.g + .24*curl.a;
    float moist = smoothstep(.16,.87,frame.weather.x);
    float band = smoothstep(.484,.745,wet + .043*moist);
    if (band < .001)
        return 0.;
    float tuft = smoothstep(.33,.72,.56*curl.r + .44*belt.a);
    p += (belt.arg-.5) * vec3(4.9,4.4,2.4);
    p += (curl.rga-.5) * vec3(2.1,1.93,1.12);
    p.z += .197*p.x - .148*p.y;
    vec4 head = vapor(p / vec3(19.,19.,14.));
    float source = .44 * head.r + .22 * head.g + .34 * curl.r;
    float sheet = smoothstep(.35,.73,.37*head.a+.63*wet);
    float bank = smoothstep(.36,.68,source + .066*moist);
    // Fold back the trails downwind of the denser heads. Domain
    // distortion decreases with scale so coherent threads remain.
    vec3 track = p + (head.arg-.5)*vec3(.82,.82,.25+.28*tuft);
    vec4 veil = vapor(track / vec3(17.,17.,6.0));
    track += (veil.arg-.5) * vec3(.32,.19,.142);
    vec4 thread = vapor(track / vec3(7.8,7.8,1.71));
    vec4 silk = vapor(track / vec3(3.7,3.7,.71) + .252 * (thread.arg-.5));
    float striae = .27*veil.r + .12*veil.g + .24*thread.r + .12*thread.g + .17*silk.r + .08*silk.g;
    float streak = smoothstep(.389,.73,striae);
    float plume = smoothstep(.30,.76,.47*veil.a+.26*head.a+.27*thread.a);
    float ribbon = (.25+.88*streak)*plume + .32*streak;
    // Small, rounded ripples occur in groups at the moister edge.
    vec4 clump = vapor((track.yzx + .24*(thread.arg-.5)) / vec3(3.28,2.6,3.28));
    vec4 grain = vapor(p.zxy*.94 + .193*(clump.gar-.5));
    float tufts = smoothstep(.357,.702,.41*clump.r+.35*clump.g+.24*grain.r);
    float cell = smoothstep(.428,.694,.53*head.g+.47*veil.r);
    float knots = (.39+.61*tuft) * cell * (.09+1.47*tufts);
    return band * (.057*sheet + (.79*ribbon + .19*sheet + .27*tufts) * bank + 1.28*knots);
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

// Hexagonal ice prisms have a minimum deviation near 22 degrees.
// The red edge is just inside the white halo. Only translucent regions
// with enough well-formed crystals can retain that angular structure.
vec3 iceHalo(vec3 ray, vec3 positionKm, float depth) {
    vec3 source = apparentDirection(frame.eye.y*.001,beamDirection());
    float mu = dot(ray,source);
    if (mu < .858 || mu > .944 || depth <= .001 || depth >= .84)
        return vec3(0.);
    vec4 air = vapor(positionKm / 172. + vec3(.11,.28,.63));
    float crystals = smoothstep(.506,.684,.68*air.r+.32*air.a);
    vec3 angle = degrees(acos(mu)) - vec3(21.62,21.93,22.20);
    vec3 profile = smoothstep(vec3(-.63),vec3(.76),angle)*exp(-.49*max(angle,vec3(0.)));
    return .68 * crystals * profile * smoothstep(.858,.878,mu) * (1.-smoothstep(.21,.84,depth));
}

vec4 iceLayer(vec3 ray, float eyeHeight, bool volume, out float distanceM) {
    distanceM = 0.;
    if (cloudAmount() <= 0. || clearAboveFog() >= 1.)
        return vec4(0.);
    float r = 1. / frame.world.y;
    vec2 chord = layerChordAt(eyeHeight,ray.y,122000.,iceHeights);
    if (chord.y <= chord.x)
        return vec4(0.);
    float span = chord.y - chord.x;
    float crossing = volume ? max(smoothstep(2300.,7800.,span),
                                    1.-smoothstep(780.,1800.,abs(eyeHeight-10500.))) : 0.;
    float lengthM = min(42000.,span);
    distanceM = chord.x + .5 * lengthM;
    mat3 axes = cloudField().eastUpSouth;
    vec2 offset = vec2(18., 3.) * frame.wind.w + cloudTravel();
    vec3 origin = axes * vec3(-offset.x,r + eyeHeight,-offset.y) * .001;
    vec3 path = axes * ray * .001;
    float mass = 0.;
    if (crossing < 1.)
        mass = iceTrails(origin + path*distanceM);
    if (crossing > 0.) {
        // Sample a finite, sheared volume on long slant paths. Taper
        // both edges in height and centre the parallax on the actual
        // condensate, including when the eye is within the ice.
        float integrated = 0., moment = 0.;
        const int count = 9;
        for (int i=0; i<count; ++i) {
            float u = (float(i)+.5)/float(count);
            float t = chord.x + lengthM*u*(.59+.41*u);
            float h = eyeHeight + t*(ray.y + t*(.5*frame.world.y)*(1.-ray.y*ray.y));
            float z = (h-iceHeights.x)/(iceHeights.y-iceHeights.x);
            float edge = smoothstep(0.,.41,z)*(1.-smoothstep(.65,1.,z));
            vec3 p = origin + path*t + axes[0]*((.5-z)*1.29);
            float weight = iceTrails(p)*edge*(.59+.82*u);
            integrated += weight;
            moment += weight*t;
        }
        distanceM = mix(distanceM, moment/max(.0001,integrated),crossing);
        mass = mix(mass,integrated*(1.61/float(count)),crossing);
    }
    vec3 normal = normalize(vec3(0.,r + eyeHeight,0.) + ray * distanceM);
    float elevation = dot(normal,frame.sun.xyz);
    float slant = lengthM / (iceHeights.y - iceHeights.x);
    float depth = .463 * mass * slant * inversesqrt(1. + .066 * slant * slant);
    depth *= 1. - smoothstep(49000.,122000.,distanceM);
    float alignment = max(dot(ray,beamDirection()),.0);
    float phase = .267 + .11 * alignment + .72 * pow(alignment,10.) + .91 * pow(alignment,63.);
    vec3 beam = beamLightAt(10.5,dot(normal,beamDirection()));
    vec3 halo = iceHalo(ray, origin + path*distanceM, depth);
    vec3 source = .58*skyAt(elevation) + beam * ((phase + halo) * exp(-.36*depth));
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
