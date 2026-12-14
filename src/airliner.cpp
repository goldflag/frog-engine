#include "airside_mesh.hpp"

namespace frog::airside {
namespace {
constexpr Paint body{0xe3e4df, aircraftPaint}, wing{0xb3b7b7, aircraftPaint}, flap{0x8c9091, aircraftPaint},
    rubber{0x201f21};

// A surface of revolution about a gently rising centreline. Shared rings
// give the painted surfaces a continuous highlight around the nose.
struct Station {
    double z, y, r;
};
void shell(Builder& b, Vec3 at, std::span<const Station> sections, int sides, double lengthScale, double size,
           Paint paint) {
    auto& m = b.meshes.back();
    uint32_t base = uint32_t(m.vertices.size());
    for (size_t j = 0; j < sections.size(); ++j) {
        auto s = sections[j], a = sections[j ? j - 1 : j], c = sections[std::min(j + 1, sections.size() - 1)];
        for (int i = 0; i <= sides; ++i) {
            double angle = 2. * pi * i / sides - pi * .5, x = std::cos(angle), y = std::sin(angle);
            double slope = size * ((c.r - a.r) + (c.y - a.y) * y) / (lengthScale * (c.z - a.z));
            b.vertex(at + Vec3{x * s.r * size, (s.y + y * s.r) * size, s.z * lengthScale},
                     unit({x, y, -slope}), angle, s.z, paint);
            if (!j || i == sides)
                continue;
            uint32_t u = base + uint32_t(j - 1) * (sides + 1) + i, v = u + 1;
            m.indices.insert(m.indices.end(), {u, v, v + sides + 1, u, v + sides + 1, u + sides + 1});
        }
    }
    // End disks have axial normals. Keep them separate from the curved skin.
    for (int end = 0; end < 2; ++end) {
        uint32_t k = uint32_t(m.vertices.size());
        auto station = end ? sections.back() : sections.front();
        for (int i = 0; i < sides; ++i) {
            double angle = 2. * pi * i / sides - pi * .5;
            double x = station.r * std::cos(angle), y = station.r * std::sin(angle);
            b.vertex(at + Vec3{x * size, (station.y + y) * size, station.z * lengthScale},
                     end ? south : north, 0., 0., end ? ink : body);
            if (i < 2)
                continue;
            auto a = k + i - 1, c = k + i;
            if (!end)
                std::swap(a, c);
            m.indices.insert(m.indices.end(), {k, a, c});
        }
    }
}

// Fuselage, centre section and landing gear scale separately. A stretched
// narrow body still has the same diameter and gate clearances as its sibling.
struct JetSize {
    double length, size, span;
};
constexpr JetSize fleet[] = {
    {0., 0., 0.}, {.851, .825, .813}, {1., 1., 1.}, {1.164, 1., 1.012}, {1.706, 1.533, 1.76}};
// Wheel hubs, turbofan faces and the rounded leading lip all sit on
// the geometry. An end-on view still has depth through the inlet.
void rim(Builder& b, Vec3 p, Vec3 horizontal, double radius, Paint paint) {
    for (int i = 0; i < 8; ++i) {
        auto edge = [&](int j) {
            double a = j * pi * .25;
            return p + (horizontal * std::cos(a) + up * std::sin(a)) * radius;
        };
        b.triangle(p, edge(i), edge(i + 1), paint);
    }
}

void intake(Builder& b, Vec3 hub, double s) {
    b.tube(hub + north * (.051 * s), hub + south * (.154 * s), 1.068 * s, zinc, 16);
    b.tube(hub + north * (.068 * s), hub + north * (.049 * s), .978 * s, rubber, 16, true);
    for (int i = 0; i < 14; ++i) {
        double a = i * 2 * pi / 14.;
        auto edge = [&](double t, double r) {
            return hub + north * (.076 * s) + (east * std::cos(t) + up * std::sin(t)) * (s * r);
        };
        b.triangle(edge(a, .218), edge(a + .284, .946), edge(a + .132, .902), {0x383f43, steel});
    }
    b.tube(hub + north * (.228 * s), hub, .219 * s, iron, 7, true);
    b.tube(hub + south * (3.004 * s), hub + south * (3.75 * s), .747 * s, rail, 10, true);
    b.tube(hub + south * (3.731 * s), hub + south * (3.836 * s), .671 * s, ink, 10, true);
}

void finSide(Builder& b, double side, double size, double stretch, Paint paint) {
    constexpr Vec3 profile[] = {{.101, 5.18, 26.21},
                                {.082, 8.94, 31.106},
                                {.058, 11.722, 33.63},
                                {.053, 11.72, 36.03},
                                {.13, 4.78, 36.47}};
    auto& m = b.meshes.back();
    auto first = uint32_t(m.vertices.size());
    for (auto p : profile)
        b.vertex({p.x * side * size, p.y * size, p.z * stretch}, east * side, 36.47 - p.z, p.y - 4.78, paint);
    for (unsigned i = 0; i < 3; ++i) {
        auto a = first + i, c = a + 1;
        if (side < 0.)
            std::swap(a, c);
        m.indices.insert(m.indices.end(), {first + 4, a, c});
    }
}
void airliner(Builder& b, Jet jet, unsigned variant, unsigned livery) {
    constexpr Paint tails[][2] = {{{0x253962, aircraftPaint}, {0x4783a3, aircraftPaint}},
                                  {{0x23446a, aircraftPaint}, {0x549ac0, aircraftPaint}},
                                  {{0x32495f, aircraftPaint}, {0xd0ac71, aircraftPaint}},
                                  {{0x8c2531, aircraftPaint}, {0xcd5142, aircraftPaint}},
                                  {{0x215563, aircraftPaint}, {0x429992, aircraftPaint}},
                                  {{0x392d5f, aircraftPaint}, {0xa7788c, aircraftPaint}},
                                  {{0xedd9cf, aircraftPaint}, {0x983248, aircraftPaint}}};
    auto [l, s, w] = fleet[jet];
    Paint main = tails[livery][0], accent = tails[livery][1];
    auto at = [=](double x, double y, double z) { return Vec3{x * s, y * s, z * l}; };
    constexpr Station stations[] = {{0., 3.052, .052},     {.073, 3.047, .373},   {.264, 3.046, .696},
                                    {.658, 3.061, .994},   {1.119, 3.096, 1.196}, {1.907, 3.208, 1.516},
                                    {2.511, 3.312, 1.703}, {3.604, 3.393, 1.893}, {4.76, 3.43, 1.956},
                                    {7., 3.44, 1.97},      {26., 3.44, 1.97},     {29., 3.5, 1.87},
                                    {32., 3.78, 1.51},     {35.41, 4.33, .821},   {37.63, 4.56, .293}};
    // Pack yaw in the spare paint byte and the cross section in the two
    // least significant colour bits. The cabin details then wrap the curved
    // skin itself, right through the taper below the windscreen.
    uint32_t heading = uint32_t(std::lround(std::atan2(b.zAxis.x, b.zAxis.z) * 128. / pi) + 256) & 255u;
    uint32_t tint = (heading << 24) | (main.rgb & 0xfffffcu) | (uint32_t(jet) - 1u);
    shell(b, {}, stations, 20, l, s, {tint, cabinWindows});
    constexpr Station cowling[] = {{0., 0., 1.024},   {.128, 0., 1.128}, {.527, 0., 1.181},
                                   {1.59, 0., 1.205}, {2.84, .01, 1.03}, {3.35, .1, .79}};
    auto tyre = [&](Vec3 p, double r, double axle) {
        b.tube(p - east * axle, p + east * axle, r, rubber, 10, true);
        for (double sign : {-1., 1.})
            rim(b, p + east * ((axle + .012) * sign), north * sign, r * .517, iron);
    };
    Vec3 noseGear = at(0, .37, 5.08);
    tyre(noseGear, .369 * s, .388 * s);
    b.beam(noseGear, at(0, 1.99, 5.36), .181 * s, .224 * s, zinc);
    b.beam(noseGear + up * (.43 * s), at(0, 1.648, 6.31), .09 * s, .131 * s, rail);
    b.box(at(0, .934, 5.066), .435 * s, .141 * s, .273 * s, aluminum);
    b.box(at(0, .092, 4.746), .951 * s, .182 * s, .161 * s, stripe);
    b.box(at(0, .093, 5.41), .959 * s, .184 * s, .178 * s, stripe);
    // Low dorsal fairing, radio aerials and the bare exhaust cone.
    b.taper(at(0, 5.342, 15.84), at(0, 5.607, 15.91), .91 * s, 2.68 * l, .63 * s, 1.83 * l, ivory);
    for (double z : {7.43, 24.37})
        b.taper(at(0, 5.34, z), at(0, 5.68, z + .093), .07 * s, .35 * l, .056 * s, .121 * l, iron);
    b.tube(at(0, 4.56, 37.524), at(0, 4.586, 37.73), .201 * s, rail, 8, true);
    for (double side : {-1., 1.}) {
        auto p = [&](double x, double y, double z) { return at(x * side, y, z); };
        auto panel = [&](Vec3 a, Vec3 c, Vec3 d, Vec3 e, Paint color) {
            if (side > 0.)
                b.quad(a, c, d, e, color);
            else
                b.quad(c, a, e, d, color);
        };
        b.beam(noseGear + east * (side * .19 * s), p(.176, 1.211, 5.21), .074 * s, .095 * s, rail);
        b.box(p(.344, 1.374, 5.573), .061 * s, .459 * s, 1.366 * l, ivory);
        b.box(p(.384, 1.301, 5.93), .023 * s, .107 * s, .332 * l, rail);
        b.beam(p(.971, 3.489, .733), p(1.034, 3.531, .426), .027 * s, .031 * s, zinc);
        // The kink in the trailing edge comes at the engine pylon. The outer
        // panel has more dihedral and a lightly swept, canted winglet.
        auto a = [&](double x, double y, double z) { return Vec3{x * side * w, y * s, z * l}; };
        Vec3 inA = a(1.1, 2.67, 11.8), inB = a(1.16, 2.67, 21.02), kinkA = a(5.51, 2.78, 14.08),
             kinkB = a(5.51, 2.76, 20.705), tipA = a(16.95, 4.02, 20.61), tipB = a(17., 4.04, 22.14);
        auto surface = [&](double chord) {
            return Paint{wing.rgb |
                             (((side < 0. ? 192u : 128u) + uint32_t(std::lround(chord * l * 4.))) << 24),
                         aircraftPaint};
        };
        panel(inA, inB, kinkB, kinkA, surface(9.22));
        panel(kinkA, kinkB, tipB, tipA, surface(6.625));
        Vec3 rootLo = up * (.61 * s), kinkLo = up * (.454 * s), tipLo = up * (.098 * s);
        panel(inB - rootLo, inA - rootLo, kinkA - kinkLo, kinkB - kinkLo, flap);
        panel(kinkB - kinkLo, kinkA - kinkLo, tipA - tipLo, tipB - tipLo, flap);
        panel(inA, kinkA, kinkA - kinkLo, inA - rootLo, aluminum);
        panel(kinkA, tipA, tipA - tipLo, kinkA - kinkLo, aluminum);
        panel(kinkB, inB, inB - rootLo, kinkB - kinkLo, flap);
        panel(tipB, kinkB, kinkB - kinkLo, tipB - tipLo, flap);
        for (double t : {.246, .575}) {
            Vec3 f = kinkB + (tipB - kinkB) * t - up * (.077 * s);
            b.beam(f + north * (2.76 * l), f + south * (.754 * l), .29 * s, .35 * s, aluminum);
        }
        double rise = jet == wide ? .599 : variant % 5 == 0 ? .867 : 1.711;
        Vec3 peakA = a(17.82, 4.02 + rise, 22.12), peakB = peakA + south * (.691 * l);
        panel(tipA, tipB, peakB, peakA, main);
        panel(peakA, peakB, peakB + up * (.24 * s), peakA + up * (.24 * s), accent);
        panel(p(.14, 4.28, 30.56), p(.14, 4.32, 35.78), a(6.19, 5.75, 36.92), a(6.19, 5.75, 35.22), wing);
        finSide(b, side, s, l, {main.rgb | ((livery + 1u) << 24), aircraftPaint});

        Vec3 axle = a(3.741, .588, 18.56);
        tyre(axle, .585 * s, .496 * s);
        if (jet == wide)
            tyre(axle + south * (1.43 * s), .585 * s, .496 * s);
        b.beam(axle, a(3.741, 2.57, 18.432), .246 * s, .212 * s, aluminum);
        b.beam(axle, a(1.28, 2.207, 19.481), .121 * s, .128 * s, zinc);
        Vec3 hub = a(5.78, 1.81, 11.357);
        shell(b, hub, cowling, 16, s, s, (variant & 1) ? body : main);
        intake(b, hub, s);
        b.beam(hub + up * (1.08 * s) + south * (1.639 * s), a(5.73, 2.753, 16.14), .51 * s, .592 * s,
               aluminum);
    }
    b.quad(at(-.101, 5.18, 26.21), at(-.082, 8.94, 31.106), at(.082, 8.94, 31.106), at(.101, 5.18, 26.21),
           main);
    b.quad(at(-.082, 8.94, 31.106), at(-.058, 11.722, 33.63), at(.058, 11.722, 33.63), at(.082, 8.94, 31.106),
           accent);
    b.quad(at(-.058, 11.722, 33.63), at(-.053, 11.72, 36.03), at(.053, 11.72, 36.03), at(.058, 11.722, 33.63),
           rail);
    b.quad(at(-.13, 4.78, 36.47), at(.13, 4.78, 36.47), at(.053, 11.72, 36.03), at(-.053, 11.72, 36.03),
           main);
}

void mast(Builder& b, Vec3 base, unsigned height, bool crown) {
    Vec3 top = base + up * double(height);
    b.taper(base, top, .49, .49, .271, .271, zinc);
    auto glow = [&](Vec3 p) { b.meshes.back().lights.push_back({b.origin + b.rotate(p), false}); };
    if (crown) {
        // Haneda uses radial lighting arrays with a raised central mast.
        b.tube(top - up * .352, top - up * .065, 1.897, rail, 10, true);
        b.tube(top, top + up * 2.365, .123, iron, 6);
        for (int j = 0; j < 8; ++j) {
            Vec3 out = ring(j * pi / 4.);
            auto lens = top + out * 1.99 + up * .38;
            b.beam(top + out * 1.437, lens, .621, .369, aluminum);
            b.panel(lens + out * .199, cross(up, out) * .531, up * .461 + out * .219, flood);
            if (j % 2 == 0)
                glow(lens);
        }
    } else {
        b.box(top, 4.25, 1.437, .584, rail);
        for (int j = 0; j < 4; ++j) {
            double offset = (j - 1.5) * 1.017;
            for (double y : {-.316, .341})
                b.panel(top + Vec3{offset, y, .326}, east * .43, up * .24, flood);
            if (j == 0 || j == 3)
                glow(top + Vec3{offset, 0, .337});
        }
    }
}

void tug(Builder& b, Vec3 p, bool ready) {
    b.box(p + up * .627, 2.662, .714, 4.826, ivory);
    b.box(p + up * 1.326 + north * 1.173, 2.484, .76, 1.643, marine);
    b.box(p + up * 1.773 + north * 1.173, 2.63, .161, 1.761, ivory);
    b.box(p + up * .577 + north * 2.434, 2.67, .29, .162, stripe);
    b.box(p + up * 1.12 + south * 1.1, 1.976, .263, 1.341, rail);
    for (double sign : {-1., 1.}) {
        Vec3 axle = p + up * .427 + south * (sign * 1.553);
        b.tube(axle - east * 1.421, axle + east * 1.421, .426, rubber, 8, true);
    }
    if (ready)
        b.box(p + up * 1.933 + north * 1.134, .221, .22, .231, {0xf69827, lamp});
}

void transfer(Builder& b, const Gate& bay, unsigned letter, unsigned variant) {
    bool parked = bay.occupant != vacant;
    auto [l, s, w] = fleet[bay.occupant];
    double x = -.294 * bay.span;
    // Fixed upper passage to the pivot. Its lower section slopes to L1,
    // the forward port door. Empty gates have their bridges folded back.
    Vec3 pivot{x, 7.24, 11.79};
    Vec3 cab = parked ? Vec3{-1.96 * s - 1.326, 2.928 * s + 1.281, bay.nose + l * 5.417}
                      : Vec3{x - 1.1, 5.84, 17.13};
    b.box({x, 7.24, 5.54}, 3.56, 3.29, 13.8, tinted);
    b.box({x, 8.91, 5.52}, 3.93, .386, 13.9, aluminum);
    b.box({x, 5.48, 5.54}, 3.84, .411, 13.9, rail);
    b.tube({x, 0, 11.79}, pivot, .575, rail, 6);
    b.tube(pivot - up * 2.127, pivot + up * 1.768, 2.157, ivory, 8, true);
    Vec3 section = cab - pivot;
    b.beam(pivot, cab, 2.85, 2.937, variant % 3 ? siding : tinted);
    b.beam(pivot + up * 1.46, cab + up * 1.46, 3.025, .339, ivory);
    b.beam(pivot - up * 1.5, cab - up * 1.5, 3.07, .403, rail);
    b.beam(pivot + section * .44, pivot + section * .475, 3.29, 3.49, zinc);
    b.box(cab + west * .19, 2.697, 3.21, 2.573, cladding);
    b.box(cab + east * 1.207, .492, 2.92, 2.21, ink);
    b.box(cab + west * .19 + up * 1.603, 2.876, .14, 2.731, whiteSteel);
    for (double side : {-1., 1.})
        b.box(cab + south * (side * 1.306) + up * .267, .636, .926, .041, marine);
    if (parked && variant % 2u) {
        // Ground power cable draped from under the bridge rather than a
        // second vehicle intersecting the nose-gear and tug positions.
        Vec3 start = cab - up * 1.629, stop = {-.816 * s, 2.272 * s, bay.nose + 1.382 * l};
        for (int j = 0; j < 8; ++j) {
            auto wire = [&](double t) {
                double h = std::sin(t * pi);
                return start * (1. - t) + stop * t - up * h * (1.836 * s);
            };
            b.beam(wire(j / 8.), wire((j + 1) / 8.), .056, .06, stripe);
        }
    }
    Vec3 truck = cab - section * .23;
    b.box({truck.x, (truck.y - .91) * .5, truck.z}, .889, truck.y - 1.861, .938, iron);
    b.box({truck.x, .896, truck.z}, 3.44, .401, 1.103, stripe);
    for (double sign : {-1., 1.}) {
        Vec3 foot{truck.x + 1.298 * sign, .449, truck.z};
        b.tube(foot - east * .241, foot + east * .241, .446, rubber, 8, true);
    }
    Vec3 railOffset = unit(cross(up, section)) * (-1.62);
    b.beam(pivot + railOffset + up * 1.698, cab + railOffset + up * 1.698, .132, .122, whiteSteel);
    Vec3 a = pivot + west * 2.062 - up * 1.496, c = a + south * 7.9 - up * 5.42;
    b.beam(c, a, 1.107, .406, siding);
    for (double sign : {-1., 1.}) {
        Vec3 edge = east * (.527 * sign);
        b.beam(c + edge + up * .981, a + edge + up * .981, .077, .079, ivory);
        b.beam(c + edge, c + edge + up * .981, .087, .087, ivory);
        b.beam(a + edge, a + edge + up * .981, .087, .087, ivory);
    }
    Vec3 gate{x, 10.032, 11.79};
    b.box(gate, 3.531, 1.922, .336, ink);
    b.panel(gate + south * .179, east * 1.66, up * .91, {bay.number << 24 | letter << 16, terminalGlass});
    if ((bay.number % 2) == 1)
        mast(b, {bay.span * .427, 0, 12.64}, 20 + variant % 5, letter == 0);
}

// A scissor lift for the starboard door. Its travelling platform bridges
// the gap to the aircraft without crossing either engine intake.
void loader(Builder& b, double scale, double z) {
    const double door = 2.924 * scale;
    Vec3 start{1.957 * scale, 0, z}, truck = start + east * 5.051;
    constexpr Paint blue{0x34607c, steel};
    b.box(truck + up * .931, 7.968, .47, 2.431, rail);
    b.box(truck + up * 1.176, 7.97, .186, 2.503, blue);
    for (double offset : {-2.641, 1.684, 2.899}) {
        Vec3 hub = truck + east * offset + up * .416;
        b.tube(hub + north * 1.226, hub + south * 1.226, .413, rubber, 8, true);
        for (double side : {-1., 1.})
            rim(b, hub + south * (side * 1.237), east * side, .223, zinc);
    }
    Vec3 cab = truck + west * 3.006;
    b.box(cab + up * 1.386, 1.879, .64, 2.401, ivory);
    b.taper(cab + up * 1.696, cab + up * 2.426 + east * .208, 1.817, 2.337, 1.406, 2.261, marine);
    b.box(cab + up * 2.472 + east * .206, 1.569, .188, 2.418, whiteSteel);
    b.box(cab + up * 1.017 + west * .979, .21, .396, 2.466, ink);
    b.box(cab + up * 1.38 + west * .941, .056, .136, 2.384, stripe);
    auto low = truck + east * .866 + up * 1.287, high = truck + east * .866 + up * door;
    for (double side : {-1., 1.}) {
        auto bar = south * (side * .969), axis = east * 2.318;
        b.beam(low + bar + axis, high + bar - axis, .158, .284, rail);
        b.beam(low + bar * .788 - axis, high + bar * .788 + axis, .168, .284, blue);
        b.tube(low * .5 + high * .5 + bar * .72, low * .5 + high * .5 + bar * 1.114, .157, stripe, 6, true);
        auto end = start + up * door + south * (side * 1.048);
        b.beam(end + east * .093 + up * 1.207, end + east * 3.411 + up * 1.207, .071, .089, stripe);
        for (double d : {.167, 1.694, 3.271})
            b.box(end + east * d + up * .6, .086, 1.26, .084, rail);
    }
    b.box(high, 6.137, .317, 2.589, rail);
    b.box(high + up * 1.45, 6.074, 2.604, 2.514, cladding);
    b.box(high + up * 2.787, 6.16, .119, 2.581, whiteSteel);
    b.box(high + up * .418, 6.142, .352, 2.578, blue);
    b.box(high + up * 1.377 + west * 3.079, .107, 2.349, 2.107, ink);
    b.box(start + up * door + east * 1.55, 3.021, .246, 2.199, iron);
}

void service(Builder& b, double x, double z, unsigned variant) {
    // Unit load devices and a tug, or a catering body on a high-loader.
    // Trucks remain on the open starboard side of a nose-in bay.
    Vec3 point{x, 0, z};
    if (variant % 3u) {
        int n = variant % 2u ? 2 : 3;
        for (int i = 0; i < n; ++i) {
            Vec3 p = point + south * (2.885 * i);
            for (double off : {-.88, .88})
                b.box(p + up * .212 + south * off, 1.67, .408, .43, rubber);
            b.box(p + up * .517, 1.811, .186, 2.407, rail);
            b.box(p + up * .626, 1.769, .118, 2.368, stripe);
            b.taper(p + up * .673, p + up * 1.176, 1.163, 2.11, 1.745, 2.11, aluminum);
            b.box(p + up * 1.731, 1.748, 1.123, 2.109, (variant + i) % 3 ? canvas : cladding);
            b.box(p + up * .431 + north * 1.437, .169, .128, .515, rail);
        }
        point = point + north * 3.162;
        b.box(point + up * .34, 1.832, .62, 2.541, ink);
        b.box(point + up * .882, 1.993, .533, 3.232, whiteSteel);
        b.box(point + up * 1.507 + north * .372, 1.74, .914, 1.443, marine);
        b.box(point + up * 2.022 + north * .372, 1.921, .15, 1.763, whiteSteel);
        b.box(point + up * 1.007 + north * 1.628, 1.855, .141, .149, stripe);
    } else {
        for (double off : {-2.492, 2.513}) {
            Vec3 p = point + up * .457 + south * off;
            b.tube(p - east * 1.243, p + east * 1.243, .456, rubber, 8, true);
        }
        b.box(point + up * .818, 2.445, .461, 7.89, rail);
        b.box(point + up * 1.427 + north * 2.93, 2.512, .947, 2.164, ivory);
        b.taper(point + up * 1.867 + north * 2.93, point + up * 2.796 + north * 2.73, 2.46, 2.069, 2.394,
                1.519, marine);
        b.box(point + up * 2.852 + north * 2.73, 2.51, .186, 1.854, whiteSteel);
        b.box(point + up * 2.468 + south * .97, 2.563, 2.628, 5.735, cladding);
        b.box(point + up * 1.361 + south * .97, 2.593, .174, 5.781, stripe);
        b.box(point + up * 2.203 + south * 3.906, 2.28, 1.934, .17, rail);
    }
}
} // namespace

void stands(Builder& b, std::span<const Gate> gates, unsigned letter) {
    Basis hold(b);
    for (auto& bay : gates) {
        unsigned variant = bay.number * 173u + letter * 31u;
        bool parked = bay.occupant != vacant;
        uint32_t flags = uint32_t(bay.occupant) | ((bay.number & 1u) << 3u) | (letter == 0 ? 16u : 0u);
        uint32_t features = uint32_t(std::round(bay.span)) | (parked ? 128u : 0u);
        hold.at(b, {bay.x, .104, bay.z}, bay.out);
        Basis frame(b);
        double d = bay.nose + (bay.span >= 61. ? 75. : bay.occupant == longBody ? 49. : 45.);
        if (!parked && bay.span < 32.)
            d = 24.;
        uint32_t yaw = uint32_t(std::lround(std::atan2(b.zAxis.x, b.zAxis.z) * 128. / pi) + 256) & 255u;
        uint32_t info = features << 24 | yaw << 16 | flags << 8 | bay.number;
        b.panel({0, 0, d * .5}, west * (bay.span * .5), south * (d * .5), {info, standPaving});
        transfer(b, bay, letter, variant);
        if (parked) {
            service(b, bay.span * .316, 18. + double(variant % 5), variant);
            if (variant % 5u == 3u && bay.span > 38. && bay.occupant != regional) {
                auto dimensions = fleet[bay.occupant];
                loader(b, dimensions.size, bay.nose + 5.417 * dimensions.length);
            }
            if (variant % 3u || bay.occupant == wide)
                tug(b, {variant % 4u ? 0. : -5., 0, 14.613}, variant % 3u == 1u);
            if (bay.span > 65. && variant % 2u == 1u)
                service(b, -bay.span * .368, 24.077, variant + 1);
            frame.at(b, {0, 0, bay.nose});
            unsigned livery = variant % 7u;
            if (!letter && bay.number < 30)
                livery = variant % 3u ? 3u : 6u;
            if (!letter && bay.number >= 47 && bay.number <= 73)
                livery = variant % 3u ? 1u : 0u;
            airliner(b, bay.occupant, variant, livery);
        }
    }
    hold.restore(b);
}
} // namespace frog::airside
