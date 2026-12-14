#ifndef FROG_TIMBER
#define FROG_TIMBER

// The overlapping reveal on a painted board carries both a small shadow
// under the lip and a bevel that catches sun along the lower edge.
vec3 paintedBoards(vec3 colour, vec3 point, inout vec3 n, float pixel) {
    if (pixel > .56 || abs(n.y) > .35)
        return colour;
    vec2 wall = vec2(dot(point.xz, vec2(n.z,-n.x)), point.y);
    float joint = foldedJoint(wall.y, .159, .008, pixel);
    float lip = foldedJoint(wall.y-.014, .159, .007, pixel);
    float resolved = 1.-smoothstep(.012,.105,pixel);
    float board = floor(wall.y / .159);
    float weather = lattice(wall * vec2(1.34,.52)).x;
    float grain = lattice(vec2(wall.x*.67,board*.72)).x;
    colour *= 1. + .135*weather*(1.-smoothstep(.16,.56,pixel)) + .133*grain*resolved;
    colour *= 1.-.43*joint+.093*lip;
    n = normalize(n + vec3(0.,.081*resolved + .18*lip-.41*joint,0.));
    return colour;
}

vec3 shingleCover(vec3 paint,vec3 p,inout vec3 n,float pixel,inout float rough) {
    if (pixel > 1.35 || n.y<.23 || n.y>.96)
        return paint;
    vec3 along = normalize(vec3(-n.z,0.,n.x));
    vec2 st = vec2(dot(p,along),dot(p,cross(along,n)));
    return roofCover(paint,slateRoof,st,vec2(1.25,5.72),along.xz,pixel,.81,rough,n);
}

// Aggregate in a cast concrete drive. The soil in the square street
// tree wells is dressed with darker, coarser bark chips.
vec3 paving(vec3 base, vec3 point, vec2 st, vec3 n, float px) {
    vec2 p = abs(n.y) < .45 ? vec2(dot(point.xz, vec2(n.z, -n.x)), point.y) : point.xz;
    float stain = lattice(p * 1.27).x;
    float grit = lattice(p * 24.9).x * (1. - smoothstep(.013, .078, px));
    float fine = lattice(p * 113.).x * (1. - smoothstep(.003, .022, px));
    float soil = 1. - smoothstep(.067, .127, base.g);
    if (soil > .5 && px < .25) {
        float root = smoothstep(.071, .417, length(st) + grit * .066);
        base *= .26 + .67 * root;
    }
    vec3 variation = (grit * .21 + fine * .26) * vec3(.91, .87, .81);
    return base * max(vec3(.16), vec3(1. + .224 * stain) + variation * (1. + 2.8 * soil));
}

// Three-digit enamel numerals. The panel carries the house number and
// local metre coordinates. Reuse the streets' signed distance glyphs.
vec3 addressPlate(uint number, vec2 st, float pixel) {
    vec2 p = st - vec2(.1925, .074);
    vec3 enamel = vec3(.026, .037, .046);
    if (pixel > .046)
        return enamel;
    int index = int(floor(p.x / .076 + 1.5));
    if (index < 0 || index > 2) {
        float screw = length(vec2(abs(p.x) - .159, p.y));
        return mix(enamel, vec3(.517, .325, .121), 1. - smoothstep(.006, .009 + pixel, screw));
    }
    uint digit = (index == 0 ? number / 100u : index == 1 ? number / 10u : number) % 10u;
    vec2 start = vec2(64. * float(digit), 64.);
    vec2 at = vec2(23., 29.) + vec2(p.x - float(index - 1) * .076, -p.y) * vec2(513., 327.);
    float sdf = textureLod(shopFont, (start + at) / vec2(1024., 512.), 0.).r - .5;
    float aa = clamp(1.61 * pixel / .076, .035, .49);
    return mix(enamel, vec3(.723, .684, .571), smoothstep(-aa, aa, sdf));
}

// The sash sits outside the curtain plane. Parallax exposes the wall or
// the opposite lining as the viewer walks past a projecting window.
void parlor(vec2 st, vec3 cloth, vec3 ray, vec3 n, float pixel, float night,
            out vec3 inside, out vec3 emission, out float attenuation, out vec2 ripple) {
    float pane = floor(st.x);
    vec2 aperture = vec2(fract(st.x),st.y);
    float seed = hash12(vec2(pane,6.41));
    float roomTone = hash12(vec2(pane,13.81));
    float detail = 1. - smoothstep(.126, .59, pixel);
    vec2 q = aperture - .5;
    vec3 tangent = vec3(n.z, 0., -n.x);
    vec2 slope = vec2(dot(ray, tangent), ray.y) / max(.091, -dot(ray, n));
    vec2 curtain = aperture + slope * vec2(.124, .072);
    vec2 width = vec2(.41, .44) * pixel + .009;

    // A half-lowered shade or two loosely gathered panels. The lining
    // behind the glass is visible through the gap between each panel.
    float motion = sin(4.71 * curtain.y + roomTone * 3.1);
    float centre = .5 + .061 * motion;
    float open = .317 * seed * seed * (.76 + .24 * motion);
    float net = smoothstep(open - width.x, open + width.x, abs(curtain.x - centre));
    float rail = .871 - .896 * seed;
    float blind = smoothstep(rail - width.y, rail + width.y, curtain.y);
    float fold = 37. * curtain.x + sin(2.1 * curtain.y - 4.1 * seed);
    float linen = .778 + .157 * sin(fold) + .138 * cos(2.16 * fold);
    float slat = foldedJoint(curtain.y, .021, .004, pixel * .45);
    float shade = mix(net, blind, step(.57, roomTone));
    float lined = mix(.54, shade, detail);
    float fabric = mix(.73, mix(linen, .751 - .41 * slat, step(.57, roomTone)), 1. - smoothstep(.031, .13, pixel));
    vec3 wall = room(aperture, ray, n, seed, pixel) * .18;
    inside = mix(wall, cloth * fabric, lined) * (.76 + .24 * smoothstep(.0, .29, aperture.y));
    attenuation = .84 + .14 * seed - .211 * lined;
    ripple = (q * q * q * .089 + vec2(seed, -seed) * .006) * detail;
    float occupied = smoothstep(.36, .46, hash12(vec2(pane, 3.14)));
    emission = night * occupied * vec3(1., .679, .371) * (.036 + .194 * roomTone)
             * (.69 + .31 * st.y) * (1. - .63 * lined);
}
#endif
