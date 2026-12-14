#ifndef FROG_PALM
#define FROG_PALM

// The stem and the leaves use the existing 1 / 17 / 1049 quad tree
// draws. Local metres keep the width of a mature frond independent of
// the height of a tall Washingtonia. No extra model or texture upload.
float palmRadius(Growth g, float h, bool fan) {
    float r = fan ? min(3.14, .32 * h) : min(5.05, .39 * h);
    return r * (.90 + .19 * entropy(g.seed + 317u));
}

float palmGirth(float trunk, float t, bool fan) {
    float flare = .52 * (1. - smoothstep(.0, .104, t));
    float collar = (fan ? .44 : .92) * smoothstep(.74, .94, t);
    return trunk * (1.09 - .15 * t + flare + collar - .16 * smoothstep(.945, 1., t));
}

vec3 palm(Growth g, float h, float radius, bool fan, uint index, vec2 q, vec3 view) {
    float collar = h - radius * .77;
    float trunk = clamp(g.trunk * h, .078, (fan ? .25 : .51));
    // The far crown and the shadow share the same cutout. Roll the
    // crown into a plan view as the eye or the sun passes overhead.
    if (index == 0u) {
        vec2 axis = length(view.xz) < .001 ? vec2(0., 1.) : normalize(view.xz);
        right = vec3(-axis.y, 0., axis.x);
        float y = mix(-.032 * h, h + .18 * radius, q.y);
        float t = (y - collar) / radius;
        float tilt = smoothstep(.34, .94, view.y);
        vec3 p = right * (q.x * 1.13 * radius) + y * up;
        p -= vec3(axis.x, 0., axis.y) * tilt * min(1., t) * (1.26 * radius);
        p.y -= tilt * t * radius * .8;
        cap = vec3(trunk / radius, t, tilt);
        tile.x = 17u;
        return p;
    }

    // Six courses with closely spaced rings at the flare and the
    // petiole bases. Leave 78 folded strips of twelve quads each.
    bool full = index >= 17u;
    if (full && index < 113u) {
        const float rings[7] = float[](.0, .085, .39, .74, .848, .94, 1.);
        uint facet = index - 17u;
        float s = (float(facet % 16u) + uv.x) * (1. / 16.);
        float t = rings[facet / 16u + uint(uv.y)];
        float y = mix(-.036 * h, collar + .065 * radius, t);
        vec3 n = spoke(TAU * s + g.phase);
        cap = n;
        right = vec3(-n.z, 0., n.x);
        tile.x = 18u;
        detailUV = vec2(s * max(1., round(TAU * trunk)), y);
        return n * palmGirth(trunk, t, fan) + up * y;
    }
    uint strip = full ? (index - 113u) % 12u : 0u;
    uint i = full ? (index - 113u) / 12u : ((index - 1u) * 9u) / 2u;
    uint key = g.seed + 701u * (i + 173u);
    bool folded = fan || i >= 72u;
    float v = folded ? (float(strip % 6u) + uv.y) * (1. / 6.) : (float(strip) + uv.y) * (1. / 12.);
    if (!full)
        v = uv.y;
    float side = full && folded ? (strip >= 6u ? uv.x : uv.x - 1.) : q.x;
    float a = g.phase + golden * float(i) + .27 * (entropy(key + 13u) - .5);
    vec3 outwards = spoke(a);
    vec3 axis = vec3(-outwards.z, 0., outwards.x);
    float variation = entropy(key + 326u);
    right = axis;
    uv = vec2(.5 * side + .5, v);
    // Some dates retain their ripe orange infructescences. Their
    // flexible stems bend over and carry loose strings of fruit.
    float day = frame.season.y > 0. ? frame.season.x : 221.;
    float ripe = smoothstep(157., 215., day) * (1. - smoothstep(292., 348., day));
    if (!fan && i >= 72u && entropy(g.seed + 373u) < .48 && ripe > 0.) {
        float reach = radius * (.171 + .188 * variation);
        vec3 stalk = up * (collar + (.27 + .16 * v - .61 * v * v) * reach);
        stalk += outwards * (trunk + reach * (1. - exp(-5. * v)) * .86);
        stalk += axis * (.083 * v * reach * sin(5. * v + TAU * variation));
        float width = .211 * reach * (.62 + .38 * ripe);
        along = -up;
        cap = vec3(variation, ripe, 1.);
        tile.x = 21u;
        return stalk + width * (axis * side + outwards * (.68 * abs(side) - .32));
    }
    float order = (float(i) + entropy(key)) / 78.;
    float stage = .9 - 1.71 * order + .20 * (entropy(key + 16u) - .5);
    float skirt = fan ? smoothstep(.48, .83, order + .12 * (variation - .5)) : 0.;
    float angle = mix(1.16 * stage, -1.42, skirt);
    float width = (fan ? .31 : .146) * (.89 + .31 * entropy(key + 388u));
    float bend = mix(.32, .92, order) * (.75 + .49 * entropy(key + 51u));
    float lengthM = radius * (.80 + .31 * entropy(key + 189u));
    lengthM *= 1. - skirt * (.09 + .32 * variation);
    bend *= 1. - .84 * skirt;
    // Older leaves sag in an arch. The newest spears point upwards.
    // Rotate the two halves towards each other about the rachis.
    vec3 span = outwards * cos(angle) + up * sin(angle);
    vec3 center = up * (collar + .11 * stage * radius) + outwards * (.71 * trunk);
    float arch = bend * (full ? v * (1. - v) * 1.76 : v * .34);
    vec3 drape = up * arch + outwards * (.18 * v * (1. - v) * bend);
    vec3 tangent = span + up * (1.76 * bend * (1. - 2. * v));
    vec3 front = normalize(cross(axis, tangent));
    float roll = v * (.83 * (entropy(key + 89u) - .5));
    vec3 fanPlane = axis + front * roll;
    if (!full) {
        vec3 across = cross(span, view);
        fanPlane += across * sign(dot(across, axis)) * .79;
        width *= fan ? .97 : 1.44;
    }
    float ripple = sin(7.4 * v + entropy(key + 24u) * TAU);
    float fold = .28 + .59 * entropy(key + 183u) + .21 * ripple;
    vec3 blade = fanPlane * side;
    if (folded)
        blade += front * fold * abs(side);
    drape += axis * (.056 * v * v * ripple);
    along = normalize(tangent);
    // Interpolate the local tangent across a folded strip. The ordinary
    // shoot basis is flat, and these blades never use the bark UVs.
    detailUV = vec2(dot(along, outwards), along.y);
    cap = vec3(variation, order, folded ? skirt : -fold);
    tile.x = fan ? 20u : 19u;
    return center + lengthM * (span * v + drape + width * blade);
}
#endif
