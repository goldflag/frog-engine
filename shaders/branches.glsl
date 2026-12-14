#ifndef FROG_BRANCHES
#define FROG_BRANCHES

// The branch construction lives in tree-height units. A single key gives
// both detail levels the same branch collar, elbow, fork and terminal bud.
const vec3 up = vec3(0., 1., 0.);
const float golden = 2.3999632;
const uint barkTile = 16u;
const float starts[12] = float[](.25, .39, .20, .53, .38, .24, .30, .44, .14, .28, .11, .34);

float entropy(uint key) {
    key = (key ^ (key >> 16u)) * 0x7feb352du;
    key = (key ^ (key >> 15u)) * 0x846ca68bu;
    return float(key >> 8u) * (1. / 16777216.);
}
vec3 spoke(float a) {
    return vec3(cos(a), 0., sin(a));
}

struct Growth {
    uint seed;
    uint form;
    bool pine;
    bool cypress;
    bool gum;
    float low;        // Height of first living branch
    float radius;     // Crown radius
    float trunk;      // Radius above root flare
    float phase;
};

Growth growth(uint traits, float height) {
    uint seed = traits >> 9u;
    bool pine = (traits & 256u) != 0u;
    uint form = pine ? 8u + ((traits >> 10u) & 3u) : ((traits >> 10u) & 7u);
    bool bay = frame.site.w == 1.;
    // A broad, high umbrella is common on mature coastal trees. Low
    // parkland favours spreading crowns over a stand's vertical leaders.
    if (bay && !pine && height > 12. && (seed & 3u) == 0u)
        form = (seed & 16u) == 0u ? 3u : 7u;
    float span = pine ? .268 : (bay ? .556 : .475);
    if (form == 3u || form == 6u)
        span *= 1.14;
    if (form == 1u || form == 4u)
        span *= .83;
    float radius = span * (.81 + .38 * entropy(seed));
    if (!pine)
        radius *= 1. + .095 * (1. - smoothstep(4., 9., height));
    float trunk = (pine ? .013 : .017) * (.76 + .54 * entropy(seed + 589u));
    return Growth(seed, form, pine, false, false, starts[form], radius, trunk, TAU * entropy(seed + 181u));
}

// A CHM maximum represents the visible crown at a measured location.
// Closed forest has broader, interlocking growth than an isolated sample.
// The Swiss and Fuji surveys retain their chart coordinates on city pages.
void forestProfile(inout Growth g, uint traits, float height) {
    float stand = float((traits >> 13u) & 7u) / 7.;
    float vigor = .87 + .26 * entropy(g.seed + 7u);
    bool bay = frame.site.w == 1.;
    bool japan = frame.globe.z > .75;
    if (!g.pine) {
        g.radius *= 1. + (bay ? .32 : .56) * stand;
        if (bay && height > 12. && entropy(g.seed + 353u) < .33) {
            // Blue gum. High, asymmetric forks with pendulous shoots.
            g.gum = true;
            g.form = (g.seed & 2u) == 0u ? 1u : 4u;
            g.radius = (.365 + .151 * stand) * vigor;
            g.trunk *= .86;
        }
    } else if (bay && height > 8.) {
        if (entropy(g.seed + 19u) < .59) {
            // Monterey cypress. A heavy fork and broad shelves of
            // foliage, with open sky below the spreading limbs.
            g.cypress = true;
            g.pine = false;
            g.form = 3u;
            g.trunk *= 1.62;
            g.radius = (.578 + .18 * stand) * vigor;
        } else {
            // Mature Monterey pine. The crown widens above a long
            // bare bole, retaining radial whorls on the leader.
            g.form = 7u;
            g.radius = (.43 + .152 * stand) * vigor;
            g.trunk *= 1.23;
        }
    } else if (japan) {
        // Hemlock and hinoki suggest fuller, more rounded spires.
        g.form = (traits & 1024u) == 0u ? 9u : 11u;
        g.radius = (.338 + .297 * stand) * vigor;
    } else {
        g.form = (traits & 1024u) == 0u ? 8u : 10u;
        g.radius = (.234 + .308 * stand) * vigor;
    }
    g.low = starts[g.form];
    if (g.pine)
        g.low += .076 * stand;
    g.radius = min(.835, g.radius);
}

vec3 leader(Growth g, float t) {
    // The horizontal offset starts and ends at a shared joint. Its scale
    // is smaller than the trunk radius at the bottom of the live crown.
    if (g.pine)
        return up * t + (.008 * max(0., t)) * spoke(g.phase + 7.2 * t);
    vec2 shift = trunkBend(t);
    if (g.cypress || g.gum)
        shift *= g.cypress ? 1.71 : 2.14;
    vec3 x = spoke(g.phase);
    return up * t + x * shift.x + vec3(-x.z, 0., x.x) * shift.y;
}

struct Limb {
    vec3 root;
    vec3 elbow;
    vec3 fork;
    vec3 tip;
    vec3 side;
    float width;
    float layer;
    uint key;
};

Limb primary(Growth g, uint i) {
    uint key = g.seed + 971u * (i + 1u);
    float k = float(g.pine ? i / 4u : i / 2u);
    float t = (k + entropy(key) * .93) / (g.pine ? 16. : 8.);
    float a = g.phase + golden * k + .49 * (entropy(key + 1u) - .5);
    bool paired = !g.pine && (i & 1u) != 0u;
    if (paired)
        a += .66 + .43 * entropy(key + 13u);
    if (g.pine)
        a += (TAU / 4.) * float(i % 4u);
    vec3 dir = spoke(a);
    vec3 side = vec3(-dir.z, 0., dir.x);
    float reach = g.radius * (.54 + .34 * entropy(key + 2u));
    float collar, end, sag;
    if (g.pine) {
        collar = mix(g.low, .997, t);
        float taper = g.form == 7u ? .29 : ((g.form == 9u || g.form == 11u) ? .51 : .76);
        reach *= pow(1. - t, taper);
        float pitch = g.form == 7u ? .161 : (g.form == 9u ? .014 : (g.form == 11u ? -.052 : -.154));
        float incline = pitch + .16 * t + .16 * (entropy(key + 3u) - .5);
        end = min(1., collar + reach * incline);
        sag = -.059 * reach;
    } else if (g.cypress) {
        collar = .27 + .47 * t;
        end = .60 + .31 * t + .085 * (entropy(key + 3u) - .45);
        reach *= (1. + .13 * cos(a - g.phase)) * (1. - .64 * smoothstep(.47, .99, t));
        sag = (.09 + .21 * entropy(key + 5u)) * reach;
    } else {
        bool umbrella = g.form == 3u || g.form == 7u || g.gum;
        float apex = max(0., t - .38) * 1.56;
        reach *= 1. + .126 * cos(a - g.phase) + .071 * cos(3. * a);
        reach *= sqrt(1. - apex * apex) * (1. - .79 * smoothstep(.63, .98, t));
        collar = mix(g.low * .61, .775, t);
        end = mix(g.low + .056, .934, t);
        end += .10 * (entropy(key + 3u) - .5) * (1. - t);
        if (umbrella || g.form == 2u)
            end += (g.gum ? .159 : (g.form == 2u ? .119 : .036)) * (1. - t);
        sag = ((umbrella ? .064 : -.032) + .166 * (entropy(key + 7u) - .5)) * reach;
    }
    vec3 root = leader(g, collar);
    vec3 tip = root + dir * reach + up * (end - collar);
    float split = .27 + .19 * entropy(key + 7u);
    vec3 elbow = mix(root, tip, split) + up * sag + side * reach * (.10 * entropy(key + 4u) - .05);
    vec3 fork = mix(root, tip, .65) + up * sag * .72 + side * reach * (.11 * entropy(key + 5u) - .055);
    if (!g.pine) {
        elbow += side * reach * (.21 * (entropy(key + 9u) - .5));
        fork += (side * (entropy(key + 10u) - .5) + up * (entropy(key + 11u) - .5)) * (.16 * reach);
        // Fair the centreline before a daughter limb inherits the joint.
        elbow = mix(elbow, mix(root, fork, split / .65), .30);
    }
    float w = g.trunk * (g.pine ? .32 : .65) * (1. - .72 * t);
    return Limb(root, elbow, fork, tip, side, w * (paired ? .65 : 1.), t, key);
}

// The smaller fork shares the parent elbow. A pair therefore has
// one trunk collar, with two leaders that diverge above it.
Limb skeleton(Growth g, uint i) {
    Limb branch = primary(g, i);
    if (!g.pine && (i & 1u) != 0u) {
        vec3 joint = primary(g, i - 1u).elbow;
        branch.elbow += .67 * (joint - branch.root);
        branch.fork += .35 * (joint - branch.root);
        branch.root = joint;
    }
    return branch;
}

// A continuous fluted trunk from below grade to the terminal leader.
// Adjacent faces share both a position and a normal at each ring joint.
vec3 bole(Growth g, uint index, vec2 q, float height) {
    const float levels[11] = float[](-.092, .0, .023, .058, .123, .212, .326, .475, .618, .761, .916);
    uint ring = index / 12u + uint(q.y);
    float t = levels[ring];
    if (g.pine && ring >= 7u)
        t += .016 * float(ring - 6u);
    float s = (float(index % 12u) + .5 * (q.x + 1.)) / 12.;
    float a = TAU * s + g.phase + .091 * sin(8.4 * t);
    float flare = exp(-35. * max(0., t));
    float taper = g.pine ? 1. - .96 * max(0., t) : 1. - smoothstep(.08, .954, t);
    float r = g.trunk * (max(.056, taper) + flare * (.66 + .28 * cos(5. * a)));
    r *= .98 + .065 * cos(a * 4. - t * 9.) + .019 * sin(21. * t + a);
    vec3 n = spoke(a);
    cap = normalize(n + up * (.028 + flare * .42));
    along = up;
    right = vec3(-n.z, 0., n.x);
    float pitch = g.pine ? 2. : 1.;
    detailUV = vec2(s * pitch * max(1., round(TAU * g.trunk * height / pitch)), t * height);
    tile.x = barkTile;
    return leader(g, t) + n * r;
}

// Solid tapered sections with slightly overlapping collars at a fork.
// The reference direction runs across a growth plane, avoiding pole flips.
vec3 wood(vec3 a, vec3 b, vec3 side, vec2 taper, float s, float t, float height) {
    vec3 d = b - a;
    float len = max(.0001, length(d));
    along = d / len;
    vec3 u = normalize(cross(side, along));
    vec3 v = cross(along, u);
    vec3 n = u * cos(TAU * s) + v * sin(TAU * s);
    cap = normalize(n + along * ((taper.x - taper.y) / len));
    right = cross(along, n);
    detailUV = vec2(s * TAU * taper.x, len * t + a.y) * height;
    tile.x = barkTile;
    float radius = mix(taper.x, taper.y, t);
    return mix(a, b, t) + radius * (n + (t - .5) * along);
}

vec3 buttress(Growth g, uint index, vec2 q, float height) {
    uint key = g.seed + (index / 6u) * 431u;
    float a = g.phase + TAU * float(index / 6u) / 8. + .27 * entropy(key);
    vec3 n = spoke(a);
    float s = (float(index % 6u) + .5 * (q.x + 1.)) / 6.;
    if (g.pine && index >= 30u) {
        // A few broken branch collars remain below the first living whorl.
        float level = g.low * (.26 + .19 * float((index - 30u) / 6u));
        vec3 start = leader(g, level);
        vec3 end = start + n * (.019 + .034 * entropy(key)) - up * .012;
        return wood(start, end, vec3(-n.z, 0., n.x), g.trunk * vec2(.31, .12), s, q.y, height);
    }
    vec3 start = n * (.26 * g.trunk) + up * (.012 + .028 * entropy(key + 1u));
    vec3 end = n * (g.trunk * (2.6 + 3.1 * entropy(key + 2u))) - up * .059;
    return wood(start, end, vec3(-n.z, 0., n.x), g.trunk * vec2(.78, .09), s, q.y, height);
}

// The two sheets of a twig share a woody axis. Both are stationary in the
// tree's growth frame, even when the camera passes between their leaves.
vec3 twig(vec3 root, vec3 d, vec3 side, float twist, float width, vec2 q) {
    along = normalize(d);
    vec3 v = normalize(cross(side, along));
    right = v * sin(twist) + cross(along, v) * cos(twist);
    return root + d * q.y + right * (q.x * .5 * width);
}

// A shrub group has several low axes rooted in a patch, with a fan of
// alternating outward and upright shoots. The sixteen ordinary boughs
// are sufficient here. They stay fixed as the camera circles a thicket.
vec3 thicket(Growth g, uint index, vec2 q) {
    uint key = g.seed + index * 431u;
    float ring = (.33 + .56 * entropy(key));
    vec3 n = spoke(g.phase + golden * float(index));
    vec3 root = n * (g.radius * (.07 + .39 * entropy(key + 1u))) - up * .037;
    float t = .63 + .39 * entropy(key + 2u) - .19 * ring;
    vec3 tip = n * (g.radius * ring) + up * t;
    vec3 side = vec3(-n.z, 0., n.x);
    float spread = (.55 + .34 * entropy(key + 3u)) * (.57 + .43 * g.radius);
    tile.x = 12u;
    return twig(root, tip - root, side, entropy(key + 4u) * 1.81 - .81, spread, q);
}

// Each broadleaf group uses 18 faces for the primary branch. Three forks
// take four faces apiece, then each carries four pairs of leaf sprays.
vec3 broadBranch(Growth g, Limb b, uint index, vec2 q, float height) {
    if (index < 18u) {
        // Sweep one tube through each major limb. Adjacent sections
        // share both ring positions and shading normals, with bark
        // running over each joint in metres along the centreline.
        uint ring = index / 6u + uint(q.y);
        float s = (float(index % 6u) + .5 * (q.x + 1.)) * (1. / 6.);
        vec3 first = b.elbow - b.root, middle = b.fork - b.elbow, last = b.tip - b.fork;
        vec3 tangent = ring < 2u ? (ring == 0u ? first : first + middle)
                                : (ring == 2u ? middle + last : last);
        along = normalize(tangent);
        vec3 u = normalize(cross(b.side, along));
        vec3 v = cross(along, u);
        vec3 n = u * cos(TAU * s) + v * sin(TAU * s);
        right = cross(along, n);
        float lengthM = length(first) + length(middle) + length(last);
        cap = normalize(n + along * (b.width / max(.001, lengthM)));
        float arc = ring < 2u ? (ring == 0u ? 0. : length(first))
                              : (ring == 2u ? lengthM - length(last) : lengthM);
        float span = max(1., round(TAU * b.width * height * .79));
        detailUV = vec2(s * span, (arc + b.root.y) * height);
        tile.x = barkTile;
        vec3 position = ring < 2u ? (ring == 0u ? b.root - .43 * b.width * along : b.elbow)
                                  : (ring == 2u ? b.fork : b.tip);
        float taper = ring < 2u ? (ring == 0u ? 1.12 : .74) : (ring == 2u ? .44 : .067);
        return position + n * (b.width * taper);
    }
    uint fork = (index - 18u) / 12u;
    uint part = (index - 18u) % 12u;
    uint key = b.key + 877u * (fork + 1u);
    float spread = .73 + .41 * entropy(key);
    float lateral = float(fork) - 1.;
    vec3 root = fork == 1u ? b.fork : mix(b.elbow, b.fork, .10 + .53 * entropy(key + 1u));
    vec3 joint = mix(root, b.tip, fork == 1u ? .87 : .49) +
                 b.side * (g.radius * .26 * lateral * spread) + up * (.122 * (entropy(key + 2u) - .51));
    if (part < 4u) {
        float s = (float(part) + .5 * (q.x + 1.)) * .25;
        return wood(root, joint, b.side, b.width * vec2(.48, .107), s, q.y, height);
    }
    uint shoot = (part - 4u) / 2u;
    key += shoot * 199u;
    // Start a shoot on each terminal cut so the exposed branch
    // tapers into twigs when its leaves fall.
    bool apex = fork == 1u && shoot == 2u;
    vec3 start = apex ? b.tip : mix(root, joint, .22 + .26 * float(shoot));
    float fan = float(shoot) * 2.2 + b.layer * 10. + .8 * entropy(key + 3u);
    vec3 outward = vec3(b.side.z, 0., -b.side.x);
    float offset = .16 + .12 * cos(fan) - .21 * smoothstep(.71, .93, b.layer);
    float rise = .012 + .102 * sin(fan) + .029 * (entropy(key + 8u) - .5);
    float reach = g.radius * (.185 + .153 * entropy(key + 4u));
    vec3 d = outward * (g.radius * offset) + b.side * (reach * sin(fan + .74)) + up * rise;
    vec3 carry = apex ? b.tip - b.fork : joint - root;
    d = mix(d, carry, (apex || shoot == 3u) ? .53 : .21);
    d.y = min(d.y + .024 * (1. - b.layer), .989 - start.y);
    // Keep the leaf scale similar on both axes of a terminal shoot.
    // A foreshortened stem should not produce a paper-thin, wide fan.
    float size = min(reach * (.83 + .28 * entropy(key + 5u)), 3.14 / height);
    d = normalize(d) * clamp(length(d), .85 * size, 1.32 * size);
    float angle = TAU * entropy(key + 6u) + float(part & 1u) * 1.43;
    if (g.cypress) {
        // Interlaced fans, one near horizontal and one more upright.
        // The lower spray overlaps the sunlit shelf beside it.
        d.xz *= 1.15;
        d.y = .57 * d.y + .047 * (entropy(key + 37u) - .6);
        angle = 1.12 * sin(angle) + .48 * float(part & 1u);
        size *= 1.52;
    } else if (g.gum) {
        d.y -= (.11 + .049 * entropy(key + 37u)) * (1. - .52 * b.layer);
        d.xz *= .76;
        size *= .82;
    } else if (g.form == 2u && shoot > 0u) {
        // Flanking sprays trail below the tips of a willow. The
        // ascending leader retains short, upright new growth.
        float drape = 1. - smoothstep(.47, .93, b.layer);
        d.y = mix(d.y, -.142 - .12 * entropy(key + 21u), drape);
        d.xz *= 1. - .46 * drape;
        size *= 1. - .31 * drape;
    }
    tile.x = g.cypress ? 14u : 12u;
    return twig(start, d, b.side, angle, size, q);
}

// A whorl of four radial boughs. Each supports pendant branchlets on
// both sides of a drooping axis. A vertical spray fills the inner spire.
vec3 whorl(Growth g, uint face, vec2 q, float height) {
    uint layer = face / 54u;
    uint index = face % 54u;
    if (index >= 52u) {
        uint key = g.seed + 91u * layer;
        float t = float(layer) / 16.;
        float at = mix(g.low, .947, t);
        vec3 dir = spoke(g.phase + golden * float(layer));
        vec3 d = up * .082 + dir * (.057 - .039 * t);
        tile.x = 14u;
        return twig(leader(g, at), d, vec3(-dir.z, 0., dir.x),
                    entropy(key) + float(index - 52u) * 1.39, .121 - .052 * t, q);
    }
    Limb b = primary(g, layer * 4u + index / 13u);
    uint part = index % 13u;
    if (part < 6u) {
        float s = (float(part % 3u) + .5 * (q.x + 1.)) / 3.;
        if (part < 3u)
            return wood(b.root, b.elbow, b.side, b.width * vec2(1., .73), s, q.y, height);
        return wood(b.elbow, b.tip, b.side, b.width * vec2(.73, .09), s, q.y, height);
    }
    uint shoot = part - 6u;
    uint key = b.key + shoot * 157u;
    vec3 axis = b.tip - b.root;
    float span = length(axis);
    // Scale each lateral to its own insertion point. A mature
    // hemlock's lower bough may be eight metres long, much too long
    // for a single spray. Keep adjacent needles at a similar scale.
    float t = .051 + .146 * float(shoot);
    vec3 start = t < .4 ? mix(b.root, b.elbow, t * 2.5) : mix(b.elbow, b.tip, (t - .4) / .6);
    float lateral = (shoot & 1u) == 0u ? -1. : 1.;
    float sag = mix(g.form == 7u ? -.14 : -.62, -.02, b.layer) + .22 * (entropy(key) - .5);
    float reach = min(.48 * span + .016, (2.54 + .61 * entropy(key + 4u)) / height);
    float width = (.76 + .31 * entropy(key + 3u)) * reach;
    vec3 offset = normalize(axis) * (.57 + .16 * t);
    offset += b.side * lateral * (.66 - .51 * t) + up * sag;
    vec3 d = reach * offset;
    d.y = max(d.y, g.low * .69 - start.y);
    d.y = min(d.y, 1.013 - start.y);
    float twist = 1.31 * (entropy(key + 1u) - .5) + float(shoot % 3u == 1u) * 1.16;
    tile.x = 14u;
    return twig(start, d, b.side, twist, min(width, 1.35 * length(d)), q);
}

vec3 grow(Growth g, uint face, vec2 q, float height) {
    if (face < 120u)
        return bole(g, face, q, height);
    face -= 120u;
    if (face < 48u)
        return buttress(g, face, q, height);
    face -= 48u;
    if (g.pine)
        return whorl(g, face, q, height);
    return broadBranch(g, skeleton(g, face / 54u), face % 54u, q, height);
}
#endif
