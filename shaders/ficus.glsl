#ifndef FROG_FICUS
#define FROG_FICUS
// Field-pruned evergreen figs. Pairs of boughs share a low woody fork,
// then fan out into a clipped crown above the clearance line.
vec3 figTree(Growth g, uint face, vec2 q, float height) {
    if (face < 168u)
        return grow(g, face, q, height);
    face -= 168u;
    uint limb = face / 54u, part = face % 54u;
    if (part < 18u) {
        uint key = g.seed + 677u * (limb / 2u);
        float angle = g.phase + golden * float(limb / 2u) + .34 * entropy(key);
        vec3 dir = spoke(angle), side = vec3(-dir.z, 0., dir.x);
        float collar = .201 + .207 * entropy(key + 1u);
        float reach = (.55 + .31 * entropy(key + 2u)) * g.radius;
        vec3 root = leader(g, collar);
        vec3 tip = dir * reach + up * (.637 + .164 * entropy(key + 3u));
        vec3 elbow = mix(root, tip, .424) + .107 * side * (entropy(key + 4u) - .5) + up * .067;
        float width = g.trunk * (.483 + .29 * entropy(key + 5u));
        if ((limb & 1u) != 0u) {
            root = elbow;
            tip += side * .217 - dir * .116 + up * .054;
            elbow = mix(root, tip, .42) - up * .033;
            width *= .587;
        }
        vec3 fork = mix(elbow, tip, .58) - side * .036 + up * .026;
        Limb b = Limb(root, elbow, fork, tip, side, width, .3, key);
        return broadBranch(g, b, part, q, height);
    }

    // Stagger azimuth and height independently on an oblate envelope.
    // The underside hangs down, to obscure much of the inner wood when
    // viewed from eye level. Sheets stay fixed as the observer moves.
    uint shoot = (part - 18u) >> 1u;
    uint serial = shoot * 16u + limb;
    uint h = 271u * serial + g.seed;
    float y = (float(shoot) + entropy(h)) / 9. - 1.;
    float span = sqrt(max(0., 1. - y * y));
    float a = g.phase + golden * float(serial) + .194 * entropy(h + 2u);
    vec3 radial = spoke(a);
    float lobe = .051 * cos(a * 5. + g.phase) + .038 * sin(a * 3. - g.phase);
    float r = span * g.radius * (.72 + .218 * entropy(h + 1u) + lobe);
    float crown = .696 + .250 * y + .052 * (entropy(h + 3u) - .5);
    vec3 end = radial * r + up * (crown + .17 * lobe);
    vec3 d = radial * (.153 * span) + up * (.163 * y + .081 * (entropy(h + 7u) - .42));
    if ((part & 1u) != 0u) {
        // Place one of each pair just inside the crown. A different
        // growth angle prevents a continuous gap at the equator.
        end -= radial * (.084 * span);
        d += up * (.122 - .27 * entropy(h + 6u));
    }
    float twist = TAU * entropy(h + 4u) + float(part & 1u) * 1.571;
    float size = .194 + .081 * entropy(h + 5u);
    tile.x = 12u;
    return twig(end - d, d, vec3(-radial.z, 0., radial.x), twist, size, q);
}
#endif
