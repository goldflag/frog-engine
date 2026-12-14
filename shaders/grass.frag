#version 450
#extension GL_GOOGLE_include_directive : require
#include "atmosphere.glsl"
#include "light.glsl"
#include "grass.glsl"
#include "shoot.glsl"

layout(location = 0) in vec2 uv;
layout(location = 1) in vec3 relative;
layout(location = 2) flat in vec4 dye;
layout(location = 3) flat in vec4 shape;
layout(location = 4) flat in int part;
layout(location = 0) out vec4 color;

void main() {
    float y = uv.y;
    float x = uv.x;
    float seed = dye.w;
    vec3 leaf = dye.rgb;
    float twist = 0.;
    float open = y;

    if (part == blades) {
        // Splayed stems share a bent fan, but each blade has a different
        // centre line, cut height, fold and taper. Their gaps write no depth.
        float p = clamp(.5 + .5 * x, 0., 1.) * shape.w;
        // Test the two adjacent stems too. The tips can then cross each
        // other and leave their original lanes without clipping.
        vec3 random = grassRandom(floatBitsToUint(seed) ^ ((uint(p) + uvec4(0, 1, 2, 3)) * 2891336453u)).xyz;
        vec3 lengthScale = .51 + .49 * random;
        // Keep a few short, broken blades among the taller ones. A
        // fan viewed from above should not reveal its straight root.
        vec3 broken = smoothstep(.76, .96, fract(random * 17.27));
        lengthScale *= 1. - .81 * broken;
        float end = 1. - .73 * smoothstep(.64, 1., abs(x));
        vec3 level = y / (lengthScale * end);
        vec3 lean = fract(random * 227.9) - .5;
        vec3 bend = .53 * (fract(random * 142.1) - .5) + 2.35 * lean * level * level;
        vec3 r = (.285 + .15 * fract(random * 53.2)) * (1. - .22 * level) * (1. - smoothstep(.52, 1., level));
        vec3 delta = fract(p) - vec3(-.5, .5, 1.5) - bend;
        vec3 margin = r - abs(delta);
        int i = margin.x > margin.y ? 0 : 1;
        if (margin.z > margin[i])
            i = 2;
        if (margin[i] <= 0.)
            discard;
        float fold = delta[i] / max(.0001, r[i]);
        twist = lean[i] * 2.74 + .54 * fold + .49 * level[i];
        float rib = 1. - smoothstep(.04, .24, abs(fold));
        float pigment = fract(random[i] * 32.19);
        leaf = mix(leaf, vec3(.327, .239, .087), .60 * smoothstep(.92, 1., pigment));
        leaf *= .78 + .42 * pigment + .16 * rib + .10 * fold;
        open = level[i];
    } else if (part == fallenLeaf) {
        vec3 blade = litterBlade(uv, seed);
        if (blade.x > .0)
            discard;
        float rib = 1. - smoothstep(.0, .057, abs(blade.y));
        float freckle = sin(7. * y + 3. * x + seed * 19.);
        float spot = sin(17. * y - 9. * x + seed * 35.) * sin(21. * x + 7. * y + 3.7 * freckle);
        leaf *= .79 + .31 * rib + .13 * blade.z + .27 * blade.y;
        leaf *= .96 - .35 * smoothstep(.43, .89, spot + .43 * freckle);
        twist = .94 * blade.y + .29 * spot;
        open = .42;
    } else if (part == seedling) {
        vec4 spray = leafSpray(vec2(.5 + .5 * x, y), seed);
        leaf *= .47 + 1.37 * spray.x * spray.x;
        leaf = mix(leaf, vec3(.11, .069, .036), spray.y);
        twist = spray.z * 1.34;
        open = clamp(y + .35 * spray.w, 0., 1.);
    } else if (part == frond) {
        // Alternate paired leaflets along a curved central rib. Their
        // stem attachments stay fixed as their tips taper and curl up.
        float rib = x + .16 * (seed - .5) * sin(y * 3.14159);
        float radius = abs(rib);
        float pairs = floor(10. + 7. * seed);
        float u = y - radius * (.12 + .078 * seed);
        float side = rib > 0. ? .44 : 0.;
        float pinna = u * pairs + side;
        float joint = (floor(pinna) + .5 - side) / pairs;
        float span = sin(3.14159 * clamp((joint - .075) / .925, 0., 1.));
        span = pow(max(.001, span), .72) * mix(1.02, .66, joint);
        float mottling = fract((floor(pinna) + 1.) * (3.15 + seed) + side);
        span *= .74 + .30 * mottling;
        float along = radius / span;
        float fold = fract(pinna) - .5;
        float width = .32 * (1. - along * along) * (1. + .15 * sin(44. * along));
        bool stalk = radius < .041 - .031 * y;
        if (!stalk && (u < .075 || abs(fold) > width))
            discard;
        leaf *= stalk ? 1.38 : .82 + .27 * along + .27 * fold + .18 * (1. - smoothstep(.02, .078, abs(fold)));
        twist = fold * 1.87 + rib * .74 + .72 * (mottling - .5);
    } else if (part == rosette) {
        float rib = x + .11 * sin(y * PI);
        float vein = fract(8. * y - 1.24 * abs(rib));
        float rim = sin(PI * y) * (.74 + .24 * y + .054 * cos(vein * TAU));
        if (abs(rib) > rim)
            discard;
        leaf *= .85 + .26 * (1. - smoothstep(.02, .09, abs(rib))) + .13 * smoothstep(.77, 1., vein);
        twist = rib * .73;
    } else if (part == seedHead) {
        // Alternating kernels along an oat panicle and the fine awns above.
        float panicle = (y - .60) * 2.5;
        float r = .095 - .052 * y;
        if (panicle > 0.) {
            float axis = panicle * 9. - .86 * abs(x) + (x > 0. ? .5 : 0.);
            float grain = 1. - smoothstep(.035, .32, abs(fract(axis) - .5));
            r += (.082 + .69 * grain) * sin(panicle * PI);
            leaf *= vec3(1.37, 1.31, 1.22) * (.86 + .24 * grain);
        }
        if (abs(x) > r)
            discard;
        twist = x;
    } else if (part == flowerStem) {
        float leafY = y - abs(x) * .24 - (x < 0. ? .27 : .41);
        float r = .061 + .91 * (1. - smoothstep(.0, .067, abs(leafY)));
        if (abs(x) > r)
            discard;
    } else {
        float d = length(uv);
        float angle = atan(uv.y, uv.x + .00001);
        float petal = cos(angle * floor(7. + 6. * seed));
        if (d > .79 + .21 * petal)
            discard;
        float pollen = 1. - smoothstep(.23, .33, d);
        leaf *= .80 + .137 * petal + .16 * d;
        leaf = mix(leaf, vec3(.64, .313, .014), pollen);
        open = 1.;
    }

    vec3 normal = normalize(vec3(-shape.x, 1., -shape.y));
    float a = shape.z + twist;
    vec3 face = vec3(cos(a), 0., sin(a));
    vec3 n = normalize(normal + face * (part == bloom ? .27 : .87));
    if (part == fallenLeaf)
        n = normalize(normal + .23 * twist * face);
    vec3 ray = normalize(relative);
    float distanceM = length(relative);
    float distant = smoothstep(4., 19., distanceM) * (part == seedling ? .23 : 1.);
    float h = frame.eye.y + relative.y;
    vec2 chart = frame.site.xy + relative.xz * vec2(frame.site.z * frame.world.y / frame.globe.x, 1.);
    float lit = visibility(vec3(chart.x, h, chart.y), normal);
    vec2 terrainLight=reliefVisibility(relative.xz,h);
    float up = smoothstep(.03, .87, open);
    float wet = weatherRain();
    float snow = snowfall() * (.38 + .62 * smoothstep(.30, .84, up + .31 * seed));
    leaf *= mix(vec3(.90, .95, .86), vec3(1.21, 1.14, 1.03), up) * (1. - .22 * wet);
    leaf = mix(leaf, dye.rgb * (1. - .15 * wet), .66 * distant);
    leaf = mix(leaf, vec3(.70, .76, .81), snow);
    float direct = max(0., dot(n, beamDirection()));
    float through = pow(max(0., dot(ray, beamDirection())), 4.) * (.14 + .35 * up) * (1. - snow);
    float gloss = pow(max(dot(reflect(ray, n), beamDirection()), 0.), 18.) * (.018 + .086 * wet);
    vec3 sky = surfaceSky(h,relative.xz) * terrainLight.y * vec3(1.42, 1.24, 1.07);
    vec3 sun = beamLight(.001 * h) * (lit * (sunTransmission(relative)*terrainLight.x));
    vec3 diffuse = .56 * max(0., dot(normal, beamDirection())) + .42 * direct + through * vec3(1., 1.16, .60);
    diffuse = mix(diffuse, vec3(max(0., dot(normal, beamDirection()))), .72 * distant);
    vec3 radiance = leaf * (sky + sun * diffuse) + sun * gloss;
    // Stems shade each other at ground level. Exposed tips transmit much
    // more light, particularly when looking back through them at sunset.
    radiance *= mix(.78 + .28 * up, 1., .79 * distant);
    // The entire meadow fits in the first 52 m of air. Keep the cloud
    // shadow, nearby mist and lightning, skipping the distant ray march.
    float haze = frame.stream.w * frame.weather.w * distanceM * .001;
    if (haze > .0001) {
        haze *= exp(-max(.0, h) * mix(.00085, .0034, marineLayer())) * (1. - .45 * wet);
        vec3 mist = (skylight() + beamLight(.25) * .22) * (1. - wet * .77);
        radiance = mix(radiance, mist, 1. - exp(-haze));
    }
    color = displayColor(precipitation(radiance, ray, distanceM));
}
