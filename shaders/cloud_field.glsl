#ifndef FROG_CLOUD_FIELD
#define FROG_CLOUD_FIELD
#include "optics.glsl"
#include "repeat.glsl"
#include "cloud_rolls.glsl"

const float skyCeilingMetres = skyCeiling * 1000.;
// Keep the full cloud deck in view on a climb. The local volume and
// the global cloud map share this distance fade at the handoff.
float cloudRange() {
    return mix(126000.,236000.,smoothstep(8500.,53000.,frame.eye.y));
}
float cloudReach(float distanceM) {
    float limit = cloudRange();
    return 1. - smoothstep(.445*limit,limit,distanceM);
}

layout(binding = 42) uniform texture3D turbulence;
vec4 vapor(vec3 p) {
    return textureLod(sampler3D(turbulence, repeatLinear), p, 0.);
}
float cellular(vec3 p) {
    return dot(vapor(p).rgb, vec3(.36, .48, .16)) + .04;
}
// All lengths in this file are metres. Cloud coordinates move in an Earth-fixed
// basis so a flight, a camera cut and a stationary shot see the same field.
bool hasScud() {
    return frame.scud.x > .001 && frame.scud.z >= 5.;
}
float weatherRain() {
    return frame.stream.w * frame.wind.z;
}
vec2 cloudTravel() {
    // The correction keeps old displacement when the wind turns mid-flight.
    return frame.wind.xy * frame.wind.w + frame.advection.xy;
}
// Retain the stock global cloud map for callers without a weather profile.
float cloudAmount() {
    return frame.stream.w * (frame.weather.z > 0. ? smoothstep(0., .17, frame.weather.x) : 1.);
}
// The lower condensation envelope includes humid slopes beneath the
// reported main deck. The actual base is displaced only where the wind
// and topography sustain an updraft.
float mountainLayer() {
    float tropics=1.-smoothstep(.39,.76,abs(frame.globe.y));
    float shallow=(1.-smoothstep(.59,.85,frame.weather.x)) *
                  (1.-smoothstep(2800.,5600.,frame.weather.z));
    return tropics * shallow * min(.66*frame.weather.y,1050.);
}
vec2 cloudLimits() {
    return vec2(frame.weather.y-mountainLayer(),frame.weather.y+frame.weather.z);
}
struct CloudField {
    vec3 origin;
    vec3 planet;
    mat3 eastUpSouth;
    vec3 shear;
    float threshold;
    float sheet;
    float stretch;
    float convection;
    CloudRolls rolls;
};
// Dense precipitation can reduce visibility as much as fog. Only a low,
// shallow layer can form a marine inversion.
float marineLayer() {
    float low = 1. - smoothstep(1200., 2300., frame.weather.y);
    float shallow = 1. - smoothstep(900., 1450., frame.weather.z);
    return low * shallow * smoothstep(.45, 1.2, frame.weather.w);
}
float clearAboveFog() {
    return marineLayer() * (1. - smoothstep(.73, .90, frame.weather.x));
}
CloudField cloudField() {
    vec2 lon = frame.stream.xz;
    vec3 up = vec3(lon * frame.globe.x, frame.globe.y);
    mat3 axes = mat3(vec3(-lon.y, lon.x, 0.), up, vec3(lon * frame.globe.y, -frame.globe.x));
    vec2 travel = cloudTravel();
    vec3 motion = axes * vec3(travel.x, 0., travel.y);
    // Moist ocean air trapped below an inversion often leaves clear sky above.
    float coverFraction = frame.weather.x * (1. - .56 * clearAboveFog());
    float threshold = .668 - .272 * coverFraction - .099 * smoothstep(.61, .96, coverFraction);
    // Deep convection is local. Rain may reach the ground from one
    // anvil while a brighter sector of the front remains in view.
    threshold += .061 * smoothstep(3600., 7900., frame.weather.z) * smoothstep(.56,.93,coverFraction);
    vec3 shear = axes * vec3(frame.wind.x, 0., frame.wind.y) * (.012 * min(4100., frame.weather.z));
    float sheet = smoothstep(.67, .94, frame.weather.x);
    float convection = smoothstep(3800., 7750., frame.weather.z);
    float stretch = .38 + .298 * convection;
    // Split the position at two exact power-of-two periods. Keep the
    // sub-metre phase of fine turbulence even at continental distances.
    vec3 planet = fract((up / frame.world.y - motion) * (1. / 131072.));
    return CloudField(frame.surfaceOrigin.xyz - motion, planet, axes, shear, threshold, sheet, stretch, convection,
                      cloudRolls(axes,travel,sheet,convection));
}

// A narrow condensation zone, rising thermals and erosion in the drier
// air above. The updrafts and their moisture are shared by the cloud and
// light marches to keep self-shadowing registered with the visible edge.
struct Parcel {
    float density;
    float shade;
    float cap;
    float body;
    vec3 core;
    vec3 flank;
    float floorOffset;
    float erosion;
    vec2 tower;
};
float cloudProfile(float h, float cap, float floorOffset, float sheet, vec2 tower) {
    // A shallow, ragged condensation plane and a much deeper, uneven
    // inversion. The same shape is used by the sun and the viewer.
    float floorHeight = mix(.080, .136, sheet);
    float top = h + tower.y;
    return (.236 + .125 * sheet) * (1. - smoothstep(0., floorHeight, h - floorOffset)) +
           h * h * cap + .265 * smoothstep(.63, 1., top);
}
// Rising liquid water becomes a smoother, wind-sheared lens of ice
// near the inversion. The thickness tapers towards the outer edge.
float cloudHead(float h, vec2 tower, float shape) {
    if (tower.x <= 0.)
        return shape;
    float z = h + tower.y - .823;
    float ice = tower.x - .117 - (z>.0 ? 23. : 11.)*z*z;
    float neck = tower.x - .204 - .12*(h-.55)*(h-.55) - 20.*max(0.,z)*max(0.,z);
    neck -= .51*(1.-smoothstep(.051,.18,h));
    float support = clamp(shape,-.18,.11);
    float cap = max(ice,neck) + .28*support;
    float bridge = max(0., .079 - abs(cap-shape));
    return max(shape,cap) + 3.12 * bridge*bridge;
}
float plume(vec4 thermal) {
    // Square the distance to the rising core. An unmodified cellular
    // field has a cone at each centre, which cuts spikes into the top.
    float radius = 1. - thermal.g;
    return .181 * thermal.r + .315 * (.76 - radius * radius) + .062 * thermal.b;
}
float mantle(vec4 ripple, float h, float shape, float cellularCover) {
    float billows = cellularCover * smoothstep(.075,.34,h);
    float relief = .204 * (ripple.r - .5) + .202 * (ripple.g - .47) + .091 * (ripple.b - .47);
    float radius = 1. - ripple.g;
    float lobe = .122 * (ripple.r - .5) + .352 * (.297 - radius * radius) + .074 * (ripple.b - .47);
    return mix(relief, lobe, billows) * (.51 + .28 * cellularCover) * smoothstep(-.132,-.025,shape);
}
float condensed(float shape, float h, float deep, float soft) {
    float density = smoothstep(.009+.004*deep-soft, .081-.018*deep+soft, shape);
    return density * smoothstep(0., .017, h) * (1. - smoothstep(.95, 1., h));
}
// Band-limit each erosion octave by its projected size. The three
// strongest cellular bands have spacings of about 256, 79 and 24 m.
vec3 erosionBands(float footprint) {
    return 1. - smoothstep(vec3(42., 14., 4.), vec3(145., 49., 16.), vec3(footprint));
}
Parcel cloudSample(CloudField field, vec3 delta, float h, vec3 detail, float soft, float lift) {
    vec3 up = field.eastUpSouth[1];
    delta -= field.shear * (h * h) * (1. + 1.63 * field.convection * smoothstep(.54,.88,h));
    vec3 below = delta - up * (frame.weather.y + h * frame.weather.z);
    vec3 projected = field.planet + below * (1. / 131072.);
    // Large regions of clear and moist air. The intermediate octave
    // breaks up wind-aligned streets into distinct convective cells.
    vec4 region = vapor(projected * 2.);
    vec4 weather = vapor(projected.yzx * 7. + .083 * (region.gbr - .5));
    float deep = field.convection;
    if (deep > 0.)
        weather = mix(weather,vapor(projected.yzx*4. + .067*(region.gbr-.5)),deep);
    float sheet = field.sheet;
    float cellularCover = 1. - .86 * sheet * (1. - deep);
    // Air masses tens of kilometres across separate trains of cumulus.
    // The narrow octave breaks up the edges of the moister corridors.
    float corridor = .68 * (region.r - .5) + .32 * (region.a - .5);
    float humidity = .34 * region.r + .37 * weather.r + .29 * weather.a;
    humidity += (.45 * cellularCover) * corridor - .027 * cellularCover;
    vec3 base = field.planet + delta * (1. / 131072.);
    vec3 coord = (field.origin + delta) * (1. / 8192.);
    vec3 core = base * 12. - up * (field.stretch * h * frame.weather.z * (12. / 131072.));
    core += (weather.gab - .5) * .064;
    vec4 thermal = vapor(core);
    float body = .442 * humidity - field.threshold + lift * (1. - .62*h);
    float cap = mix(.245, .40, sheet) + .43 * (.5 - humidity);
    vec2 tower = vec2(0.);
    if (deep > 0.) {
        // Warmer air supports a deeper layer. Correlation at two
        // horizontal scales leaves short-lived cells beside the taller
        // storm complexes and prevents a repeated ring of similar tops.
        vec4 system = vapor(projected.zxy + .27);
        float warm = .54*system.r + .34*system.a + .12*system.g;
        // A rising complex can span many kilometres and contains
        // several successive turrets. Do not key the height of each
        // turret directly to high-frequency texture in the updraft.
        float buoyancy = .76*warm + .24*region.a;
        float coreLift = smoothstep(.435,.758,buoyancy);
        float height = .18 + .13*region.g + .86*coreLift;
        float spread = smoothstep(.567,.724,buoyancy);
        float sink = .38*(.623-warm) + .097*(.58-region.a);
        float moisture = .38*region.r + .32*region.g + .30*weather.a;
        float support = smoothstep(.374,.707,moisture);
        float head = spread*(.13+.87*support)*(.226+.092*sheet);
        tower = vec2(head,sink)*deep;
        float strength = mix(.14,.263,sheet);
        cap = mix(cap, strength/(height*height)-.073*coreLift,deep);
        // The moist column below a thermal holds it together as it rises.
        // Only vigorous updrafts keep growing above the lower shelf.
        float radius = 1. - weather.g;
        float root = .184*(.298-radius*radius) + .091*(region.g-.47);
        float stem = .124*coreLift*(.71-h) + .051*support*(1.-h);
        body += deep * (root + stem - .022 * (1. - coreLift));
    }
    float roll = rollLift(field.rolls,below,region,weather);
    body += roll*(1.-.31*h);
    cap -= .42*roll;
    float floorOffset = .018 + (.5 - weather.a) * .085 + (region.g - .47) * .052;
    float shape = body + plume(thermal) - cloudProfile(h, cap, floorOffset, sheet, tower);
    shape = cloudHead(h,tower,shape);
    float ice = smoothstep(.138,.22,tower.x) * smoothstep(.64,.832,h+tower.y);
    float rough = 0., erosion = 0.;
    // Break eroded edges at three successively finer scales. Curl the
    // smaller holes around the preceding octave, avoiding concentric blobs.
    vec3 flank = coord.zxy * 2. + (thermal.arg - .5) * .082;
    if (shape > -.132) {
        vec4 ripple = vapor(flank);
        // A kilometre-scale lobe rides on each updraft. Its quadratic
        // radius leaves room for fine filaments along the silhouette.
        float billows = cellularCover * smoothstep(.075,.34,h);
        rough = mantle(ripple, h, shape, cellularCover) * (1.-.27*deep-.54*ice);
        shape += rough;
        if (detail.x > .01) {
            // The outer surface overturns relative to the core. Shift
            // only the small scales so the low-frequency shadow stays put.
            vec3 updraft = up * (frame.wind.w * (1. / 8192.));
            vec4 whirl = vapor((coord - updraft * 1.2).yzx * 8. + .165 * (ripple.arg - .5));
            erosion = detail.x * (.147*(whirl.g-.47) + .067*(whirl.r-.5) + .066*(whirl.b-.47));
            if (detail.y > .01) {
                vec4 eddy = vapor((coord - updraft * 1.9) * 26. + .172 * (whirl.gra - .5));
                erosion += detail.y *
                           (.097*(eddy.g-.47) + .047*(eddy.r-.5) + .041*(eddy.b-.47));
                if (detail.z > .01) {
                    vec4 curl = vapor((coord - updraft * 2.2).xzy * 87. + .13 * (eddy.arg - .5));
                    erosion += detail.z *
                               (.042 * (curl.g-.47) + .023 * (curl.r-.5));
                }
            }
        }
        // Turbulence overturns the interface, but cannot nucleate a
        // freestanding tuft in unsaturated air far from the parent.
        erosion *= (.61 + .17 * cellularCover - .17 * billows) * smoothstep(-.055,.044,shape);
        erosion *= (1.-.19*deep-.63*ice);
        shape += erosion;
    }
    float density = condensed(shape, h, deep, soft);
    float depth = .58 * humidity + .42 * thermal.r + rough;
    return Parcel(density, depth, cap, body, core, flank, floorOffset, erosion, tower);
}
float weatherRange() {
    return 1. - smoothstep(48000., skyCeilingMetres, frame.eye.y);
}
float weatherVisibility() {
    return cloudAmount() * weatherRange() * (1. - clearAboveFog());
}
// Chord of the altitude shell in front of the eye. A downward ray from
// above the deck exits at its base. A ground ray enters through the base.
// Rationalized roots avoid cancellation within metres of a cloud boundary.
vec2 layerChordAt(float h, float y, float limit, vec2 levels) {
    float r = 1. / frame.world.y;
    float b = (r + h) * y;
    vec2 c = (h - levels) * (2. * r + h + levels);
    vec2 disc = b * b - c;
    if (disc.y <= 0. || (h >= levels.y && b >= 0.))
        return vec2(0.);
    vec2 d = sqrt(max(disc, vec2(0.)));
    float start = 0.;
    float end = b < 0. ? d.y - b : -c.y / max(b + d.y, .001);
    if (h < levels.x)
        start = b < 0. ? d.x - b : -c.x / max(b + d.x, .001);
    else {
        if (h > levels.y)
            start = c.y / max(d.y - b, .001);
        if (b < 0. && disc.x >= 0.)
            end = min(end, c.x / max(d.x - b, .001));
    }
    return vec2(start, min(end, min(cloudRange(), limit)));
}
vec2 layerChord(float y, float limit, vec2 levels) {
    return layerChordAt(frame.eye.y, y, limit, levels);
}
// Concentric intervals around the eye keep the sampling positions independent
// of the ray elevation. Redistributing every step over a changing chord would
// cut horizontal stripes across distant cloud and fog near a tangent.
struct WeatherMarch {
    float offset;
    float span;
    float ratio;
};
WeatherMarch startMarch(vec2 chord, float nearest, float spacing, float growth) {
    float radius = spacing / growth;
    float ratio = 1. + growth;
    float offset = nearest - radius;
    float k = floor(log2(max(1., (chord.x - offset) / radius)) / log2(ratio));
    return WeatherMarch(offset, radius * exp2(k * log2(ratio)), ratio);
}
vec2 nextInterval(inout WeatherMarch march, vec2 chord) {
    float left = max(chord.x, march.offset + march.span);
    march.span *= march.ratio;
    return vec2(left, min(chord.y, march.offset + march.span));
}
#endif
