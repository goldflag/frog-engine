#ifndef FROG_PHENOLOGY_WOOD
#define FROG_PHENOLOGY_WOOD

// The leaf atlas contains only the frontmost material. Revealing its
// wood texels would leave gaps wherever leaves had covered a branch.
// Trace tapered, forked stems in each fixed shoot plane instead. All
// lengths are relative to the parent so this also works on the shadow
// quad and the last, single-quad tree at aircraft altitude.
float woodKey(float k) {
    return fract(.1031 * k * (23.413 + k));
}

// Rank packets on the fixed shoot plane. In spring and autumn
// retain whole groups of leaves at the ends of some shoots.
float packetRank(bool shoot, float brightness) {
    float seed = float((tile.y >> 11u) & 1023u) * .001;
    vec2 at = uv;
    if (!shoot)
        at = mix(uv, cap.xy, cap.z);
    vec2 cluster = floor(at * (shoot ? 7. : 24.));
    float key = woodKey(dot(cluster, vec2(.137, .541)) + seed * 17.);
    float leaf = clamp(1.13 * brightness, 0., 1.);
    return shoot ? .60 * growthStage.w + .27 * key + .13 * leaf : .67 * key + .33 * leaf;
}

// Find the nearest main branch in the upright crown. Both the
// visible silhouette and the shadow use the same staggered forks.
struct ForkProfile {
    float offset;
    float span;
    float width;
    float key;
};
ForkProfile crownFork(float x, float t, float key) {
    float a = abs(x);
    float k = key + (x < 0. ? 5.11 : 0.);
    float low = .58 * growthStage.w;
    float lift = a * (.47 + .22 * fract(k) + .18 * a);
#ifndef FROG_TREE_SHADOW
    lift += .015 * sin(14. * a + k);
#endif
    float space = (.87 - low) * .174;
    float row = (t - lift - low) / space + .38;
    float i = floor(row);
    float seed = woodKey(k + i);
    float offset = (fract(row) - .31 - .37 * seed) * space;
    float span = (.32 + .14 * woodKey(k + 2.51 * i)) * (1. - .70 * smoothstep(1.5, 5.4, i));
    if (i < 0. || i > 5.)
        span = 0.;
    return ForkProfile(offset, span, space * (1.51 + .41 * seed), k + i * 7.);
}

#ifdef FROG_TREE_SHADOW
// Each shadow texel spans one to two metres. A scatter of single
// samples from terminal twigs produces disconnected spots. Project
// only the leader and the major forks, widening them by a fraction
// of a texel to account for the shoots that grow from those axes.
vec4 dormantWood(bool shoot, float pixel) {
    float key = float((tile.y >> 11u) & 1023u) * .012;
    bool hit = false;
    float plan = smoothstep(.19, .84, cap.z);
    if (plan > 0.) {
        vec2 p = cap.xy - .5;
        float d = dot(p, p);
        p += min(.023, d) * sin(19. * p.yx + 8. * p + key);
        vec2 a = abs(p);
        float offset = min(min(a.x, a.y), .707 * abs(a.x - a.y));
        hit = d < .166 && offset < min(.061, .016 + .35 * pixel) * (1. - 4. * d) * plan;
    }
    if (plan < 1.) {
        float t = 1.057 * uv.y - .045;
        float x = uv.x - .5 - dot(trunkBend(t), detailUV);
        float a = abs(x);
        float girth = max(.017 * length(detailUV), min(.071, .44 * pixel));
        ForkProfile fork = crownFork(x, t, key);
        float radius = min(.041, .006 + .34 * pixel) * (1. - .84 * a / max(.01, fork.span));
        hit = hit || a < girth * (1. - smoothstep(.17, .89, t)) * (1. - plan);
        hit = hit || (a < fork.span && abs(fork.offset) < radius * (1. - plan));
    }
    if (!hit)
        discard;
    return vec4(1.);
}
#else
float stemTest(float x, float y, float w, float pixel) {
    float r = w * (1. - .86 * y);
    // Subpixel twigs should thin to a stipple as the eye recedes. Grow
    // their footprint by at most one third. Jitter resolves the rest.
    r += min(.33 * r, .075 * pixel);
    return abs(x) / max(.00001, r);
}

// In the parent's straightened frame, a shear maps its lateral branches
// onto strips. This finds the nearest fork and one further division
// without looping over all the twigs of a crown.
float shootWood(vec2 p, float key, float pixel) {
    float t = p.y;
    if (t < -.012 || t > 1.)
        return 8.;
    float kink = .096 * (fract(key * 4.87) - .5) * t;
    float drift = .049 * sin(7.3 * t + key) + .018 * sin(19.3 * t + key * 2.);
    float x = p.x - t * drift - kink;
    // Once the gaps between secondary branches span less than a
    // sample, widen the parent a little and drop the fine forks.
    float coarse = smoothstep(.076, .19, pixel);
    float stem = stemTest(x, t, .0095 + coarse * .006, pixel);
    if (coarse >= 1.)
        return stem;
    float a = abs(x);
    float k = key + (x < 0. ? 3.11 : 0.);
    float branch = t - a * (.27 + .51 * fract(k) + .39 * a) + .016 * sin(25. * a + k);
    float count = 3.7 + 1.8 * fract(k * 3.23);
    float row = (branch - .022) * count;
    float i = floor(row);
    if (i < 0. || i > count - .76)
        return stem;
    float seed = woodKey(k + i * 2.57);
    float live = woodKey(k * 1.28 + i * .55);
    float reach = (.21 + .235 * live) * (1. - .69 * i / count);
    float along = a / reach;
    if (along > 1.17)
        return stem;
    float side = (fract(row) - (.16 + .64 * seed)) / count;
    side += a * (.066 * sin(13. * a + k) + .043 * sin(51. * a + seed));
    if (along < 1.)
        stem = min(stem, stemTest(side, along, .0051 * (1. - coarse), pixel));
    float fine = 1. - smoothstep(.031, .089, pixel);
    if (fine <= .0)
        return stem;
    // Secondary shoots alternate and point toward the growing end.
    // Vary both the insertion height and the angle to avoid a comb.
    float direction = side < 0. ? live + .41 : seed;
    float offset = .21 + .33 * fract(direction) + (side < 0. ? .16 : 0.);
    float span = .038 + .076 * fract(7.31 * direction);
    float end = abs(side) / span;
    if (end < 1.) {
        float child = a - offset * reach - abs(side) * (.42 + .73 * fract(direction * 5.19));
        child += side * .092 * sin(57. * side + k);
        stem = min(stem, stemTest(child, end, .0029 * fine, pixel));
    }
    return stem;
}

float winterProfile(vec2 p, float key, float pixel, out float ridge) {
    float t = p.y;
    float x = p.x - dot(trunkBend(t), detailUV);
    float girth = length(detailUV) * (.017 + .008 * (1. - smoothstep(.0, .093, t)));
    girth *= 1. - smoothstep(.17, .89, t);
    float trunk = t < .878 ? stemTest(x, max(.0, t) * .30, girth, pixel) : 2.;
    ridge = trunk <= 1. ? sign(x) * trunk : 0.;
    float a = abs(x);
    if (a > .474 || trunk < 1.)
        return trunk;
    ForkProfile fork = crownFork(x, t, key);
    if (a > fork.span || fork.span == 0.)
        return trunk;
    vec2 limb = vec2(fork.offset / fork.width, a / fork.span);
    return shootWood(limb, fork.key, pixel / fork.width) * .245;
}

float winterPlan(vec2 p, float key, float pixel) {
    float r = length(p);
    if (r > .49)
        return 8.;
    vec2 bent = p + .023 * sin(19. * p.yx + 8. * p + key) * smoothstep(.0, .22, r);
    float angle = atan(bent.y, bent.x + .000001);
    float sector = angle * (11. / TAU) + key;
    float i = mod(floor(sector), 11.);
    float k = woodKey(key + i);
    float offset = (fract(sector) - .24 - .52 * k) * (r + .11) * 2.05;
    float extent = .32 + .16 * woodKey(i + key * 11.);
    return shootWood(vec2(offset, r / extent), k * 7., pixel * 3.) * .49;
}

vec4 dormantWood(bool shoot, float pixel) {
    float stem;
    float ridge = 0.;
    if (shoot) {
        stem = shootWood(uv - vec2(.5, 0.), growthStage.w * 12., pixel);
        // A medium bough replaces the solid primary and associated
        // twigs. Maintain its projected area through the mesh fade.
        stem *= 1.20 + .79 * cap.z;
    } else {
        float key = float((tile.y >> 11u) & 1023u) * .012;
        stem = 2.;
        if (cap.z < 1.) {
            vec2 p = vec2(uv.x - .5, 1.057 * uv.y - .045);
            stem = winterProfile(p, key, pixel, ridge) / max(.01, 1. - cap.z);
        }
        if (cap.z > .0) {
            float plan = winterPlan(cap.xy - .5, key, pixel);
            stem = min(stem, plan / cap.z);
        }
    }
    if (stem > 1.)
        discard;
    return vec4(.5 + .43 * ridge, .53, .102 - .032 * stem, 1.);
}
#endif
#endif
