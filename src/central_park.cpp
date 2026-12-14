#include "central_park.hpp"
#include "vector_tile.hpp"
#include "pedestrians.hpp"
#include "park_details.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace frog {
namespace {
using namespace park;
// Bow Bridge. The deck and the shallow elliptical spring are independent.
// A flatter landing beyond each of the four ironwork panels meets the path.
double bowDeck(double z) {
    double t = std::min(std::abs(z) / 13.31, 1.);
    return 3.24 - .785 * (t * t * (2. - t * t)) - .06 * smooth(13.31, 21.6, std::abs(z)) -
           .31 * smooth(21.6, 30., std::abs(z)) - .58 * smooth(30., 36., std::abs(z));
}
void bowUrn(Builder& b, double x, double z, Grain& random) {
    auto y = bowDeck(z);
    b.box({x, y + .47, z}, .63, .97, .67, cream);
    for (double side : {-1., 1.}) {
        auto tile = Vec3{x + side * .317, y + .5, z};
        b.box(tile, .026, .62, .48, undercoat);
        b.box(tile + east * (.016 * side), .026, .573, .429, cream);
        b.box(tile + east * (.036 * side), .022, .494, .358, ivory);
    }
    b.box({x, y + .06, z}, .78, .17, .79, ivory);
    b.box({x, y + .89, z}, .69, .11, .74, undercoat);
    b.box({x, y + .99, z}, .79, .12, .81, ivory);
    auto p = Vec3{x, y + 1.05, z};
    turn(b, p, cream,
         {{.225, 0},
          {.228, .045},
          {.117, .112},
          {.095, .177},
          {.238, .227},
          {.335, .36},
          {.34, .431},
          {.317, .49},
          {.37, .52},
          {.37, .563},
          {.01, .57}});
    for (int j = 0; j < 24; j++) {
        double a = j * 2.4;
        double r = .139 + .15 * random();
        Vec3 root = p + up * .56 + ring(a, r);
        auto rank = uint32_t(1 + 203 * random()) << 24u;
        auto color = tint({0x456330u | rank, creeper}, .73 + .53 * random());
        auto tip = root + up * ((j % 3 == 1 ? -.142 : .092) + .114 * random()) + ring(a, .199);
        auto u = ring(a + pi * .5, .072);
        auto middle = root + (tip - root) * .619 + up * .051;
        b.triangle(root, middle - u, tip, color);
        b.triangle(root, tip, middle + u, tint(color, .81));
        if (j % 3 == 1)
            continue;
        auto bud = middle + up * (.055 + .045 * random());
        b.triangle(root - u * .24, bud, root + u * .24, color);
        Paint petals{rank | (random() > .41 ? 0xb54548u : 0xffc3a4u), creeper};
        for (int k = 0; k < 6; k++) {
            auto q = ring(a + k * pi / 3., .051) + up * .039;
            auto e = cross(up, q) * .72;
            b.triangle(bud, bud + q - e, bud + q + e, tint(petals, .77 + .256 * random()));
        }
    }
}
// Cast circles overlap. An open quatrefoil in the centre leaves a
// view of the water through the rail even at walking height.
void rosette(Builder& b, Vec3 o, double slope, double r, double side) {
    auto point = [&](double angle, double size, double offset) {
        double x = std::cos(angle) * r * size;
        return o + Vec3{side * offset, std::sin(angle) * r * size + x * slope, x};
    };
    constexpr int steps = 24;
    for (int k = 0; k < steps; k++) {
        double a = -side * 2. * pi * k / steps, c = -side * 2. * pi * (k + 1) / steps;
        auto inner = [&](double t) { return point(t, .285 + .086 * std::cos(4 * t), .008); };
        auto op = point(a, 1., 0), oq = point(c, 1., 0), ip = point(a, .823, .002), iq = point(c, .823, .002);
        b.quad(op, oq, iq, ip, cream);
        auto rebate = east * (side * .046);
        b.quad(ip, iq, iq - rebate, ip - rebate, undercoat);
        b.quad(oq, op, op - rebate, oq - rebate, ivory);
        b.quad(op - rebate, ip - rebate, iq - rebate, oq - rebate, cream);
        b.quad(point(a, .955, .018), point(c, .955, .018), point(c, .902, .018), point(a, .902, .018), ivory);
        b.quad(point(a, .485, .004), point(c, .485, .004), inner(c), inner(a), cream);
        if (k % (steps / 4) == 2)
            b.quad(point(a, .84, .003), point(c, .84, .003), point(c, .47, .003), point(a, .47, .003), cream);
    }
}
void scroll(Builder& b, Vec3 center, double r, double hand, double sign) {
    constexpr int n = 22;
    auto at = [&](int i, double thickness) {
        double a = double(i) / n;
        auto p = ring(3.9 * pi * a + 1.56, r * (1. - .94 * a) + thickness);
        return center + Vec3{0., p.x, p.z * hand};
    };
    for (int i = 0; i < n; i++) {
        auto u = at(i, .038), v = at(i, -.038), w = at(i + 1, -.038), q = at(i + 1, .038);
        if (sign * hand > 0)
            b.quad(u, v, w, q, cream);
        else
            b.quad(q, w, v, u, cream);
        b.quad(q, u, u - east * (sign * .05), q - east * (sign * .05), undercoat);
    }
}
void bank(Builder&, double, double, double, double, Grain&);
void bow(Builder& b) {
    constexpr double half = 13.31;
    Grain random{2403};
    // Eight ribs beneath the walkway. The skewbacks start just above
    // the normal pool elevation. Two bevels catch the light on the fascia.
    constexpr int segments = 44;
    auto arch = [](int k) {
        double a = k * pi / segments;
        return Vec3{0, .10 + 2.78 * std::sin(a), -half * std::cos(a)};
    };
    for (int k = 0; k < segments; k++) {
        auto a = arch(k), c = arch(k + 1);
        for (double x : {-2.34, -1.66, -.99, -.33, .33, .99, 1.66, 2.34}) {
            bool outside = std::abs(x) > 2.;
            strip(b, x, .175, a.z, c.z, a.y + .206, c.y + .206, .206, outside ? cream : undercoat);
            if (outside) {
                strip(b, x, .225, a.z, c.z, a.y + .037, c.y + .037, .036, ivory);
                strip(b, x, .228, a.z, c.z, a.y + .223, c.y + .223, .038, ivory);
            }
        }
    }
    for (int j = -6; j <= 6; j++) {
        double z = j * 1.94;
        b.box({0, bowDeck(z) - .266, z}, 4.52, .135, .14, undercoat);
    }
    // Deck boards change tone independently of the supporting ironwork.
    for (int j = -127; j < 127; j++) {
        double z = j * .17;
        auto p = tint({0x01958171, tilework}, .875 + .242 * random());
        strip(b, 0., 4.58, z, z + .164, bowDeck(z), bowDeck(z + .164), .071, p);
    }
    for (int k = -42; k < 42; k++) {
        double z = k * .514, c = z + .514;
        double y0 = bowDeck(z), y1 = bowDeck(c);
        strip(b, 0., 4.73, z, c, y0 - .065, y1 - .065, .113, {0x514942});
        for (double side : {-1., 1.}) {
            strip(b, side * 2.34, .211, z, c, y0 + .127, y1 + .127, .319, cream);
            strip(b, side * 2.35, .274, z, c, y0 + .119, y1 + .119, .043, ivory);
            strip(b, side * 2.35, .272, z, c, y0 - .146, y1 - .146, .045, undercoat);
            strip(b, side * 2.34, .162, z, c, y0 + .975, y1 + .975, .103, cream);
            strip(b, side * 2.34, .222, z, c, y0 + 1.015, y1 + 1.015, .054, ivory);
        }
    }
    for (double s : {-1., 1.}) {
        auto circles = [&](double begin, double end, int count) {
            double step = (end - begin) / count;
            for (int i = 0; i < count; i++) {
                double z = begin + (i + .5) * step;
                rosette(b, {(2.359 + (i % 2) * .007) * s, bowDeck(z) + .50, z},
                        (bowDeck(z + .2) - bowDeck(z - .2)) / .4, .393, s);
            }
        };
        circles(-13.23, 13.23, 42);
        for (double t : {-1., 1.}) {
            circles(t * 14.02, t * 21.12, 11);
            bowUrn(b, s * 2.34, t * 13.62, random);
            bowUrn(b, s * 2.34, t * 21.49, random);
            for (int j = 0; j < 3; j++) {
                double x = 3.51 + random();
                double amount = .82 + .45 * random();
                bank(b, s * x, t * (16.2 + 2.95 * j), .18 + .37 * j, amount, random);
            }
            b.box({s * 2.32, 1.21, t * 13.5}, .34, 2.22, .38, cream);
            b.box({s * 2.37, 1.21, t * 13.43}, .21, 2.21, .28, ivory);
            b.box({s * 2.54, 1.05, t * 14.96}, .78, 2.87, 2.37, stone);
            b.box({s * 2.54, 2.22, t * 14.96}, .92, .142, 2.52, chiselled);
            b.tube({s * 2.92, 1.40, t * 14.28}, {s * 3.03, 1.40, t * 14.28}, .188, bronze, 12, true);
            for (int j = 0; j < 8; j++) {
                double z = 9.85 + j * .42;
                double h = .10 + 2.78 * std::sqrt(1. - z * z / (half * half));
                double top = bowDeck(z) - .17;
                if (h + .155 >= top)
                    continue;
                auto u = Vec3{s * 2.32, h + .117, t * z};
                auto v = Vec3{s * 2.32, top, t * (z + .16)};
                b.beam(u, v, .064, .059, undercoat);
                b.beam(v, Vec3{s * 2.32, h + .117, t * (z + .34)}, .043, .062, cream);
            }
            // Leaves and volutes follow the increasing depth
            // of each spandrel towards the abutment.
            for (int i = 0; i < 5; i++) {
                double z = 13.035 - i * .82;
                double floor = .10 + 2.78 * std::sqrt(1. - (z * z) / (half * half)) + .18;
                double ceiling = bowDeck(z) - .21;
                double r = std::min(.435, (ceiling - floor) * .435);
                if (r < .074)
                    continue;
                Vec3 p{s * 2.411, (ceiling + floor) * .5, t * (z - .23)};
                scroll(b, p, r, i % 2 ? -t : t, s);
                for (int j = 0; j < 4; j++) {
                    double a = j * pi * .5 + .72;
                    Vec3 d{0., std::cos(a), std::sin(a)};
                    auto v = cross(east, d) * .075;
                    b.triangle(p + d * (.49 * r) + v, p + d * (.49 * r) - v, p + d * (1.39 * r), ivory);
                }
            }
        }
    }
    for (double end : {-1., 1.}) {
        b.box({0, .47, end * 17.63}, 4.74, 3.53, 8.59, brownstone);
        b.box({0, .07, end * 14.62}, 5.93, .47, 2.72, granite);
        for (int i = 0; i < 16; i++) {
            double a = 21.55 + i * .90, c = a + .90;
            double m = end * a, n = end * c;
            if (end < 0.)
                std::swap(m, n);
            strip(b, 0., 4.76, m, n, bowDeck(m), bowDeck(n), 2.89, weatherStone);
        }
    }
}

// Irregular, split schist near the waterline. A second layer of low
// canopy breaks the junction between the retaining wall and the bank.
void boulder(Builder& b, Vec3 p, double w, double h, double d, Grain& random) {
    constexpr int faces = 7;
    std::array<Vec3, faces> edge{}, cap{};
    for (int i = 0; i < faces; i++) {
        auto v = ring((i + .16 * random()) * 2 * pi / faces, .83 + .25 * random());
        Vec3 q{v.x * w, 0, v.z * d};
        edge[i] = p + q - up * (h * .64);
        cap[i] = p + q * (.46 + .47 * random()) + up * ((.40 + .42 * random()) * h);
    }
    auto top = p + up * h;
    for (int i = 0; i < faces; i++) {
        int j = (i + 1) % faces;
        auto p = tint(granite, .74 + .36 * random());
        b.quad(edge[i], edge[j], cap[j], cap[i], p);
        b.triangle(cap[i], cap[j], top, tint(p, 1.14));
    }
}
void bank(Builder& b, double x, double z, double elevation, double size, Grain& random) {
    boulder(b, {x, elevation, z}, 1.18 * size, size, 1.35 * size, random);
    for (int i = 0; i < 13; i++) {
        double q = 2 * pi * random();
        auto point = Vec3{x + size * std::cos(q) * .7, elevation + .28 * size, z + size * std::sin(q)};
        auto tip = point + ring(q, .35 * size) + up * ((.60 + .60 * random()) * size);
        auto a = ring(q + pi * .5, .29 * size);
        b.triangle(point - a, tip - up * (size * .28), point + a, tint(leaf, .50 + .33 * random()));
        for (int j = 0; j < 8; j++) {
            auto delta = ring(q + j * 2.39, size * (.13 + .29 * random()));
            auto t = std::lerp(.38, 1., random());
            auto bud = point + (tip - point) * t;
            auto u = cross(delta, up) * .36;
            auto mid = bud + delta * .45;
            auto mask = tint(leaf, .78 + .42 * random());
            mask.finish = creeper;
            mask.rgb |= uint32_t(1. + 196. * random()) << 24;
            b.triangle(bud, mid - u, bud + delta + up * (.081 * size), mask);
            b.triangle(bud, mid + u, bud + delta + up * (.078 * size), tint(mask, .82));
        }
    }
}
double gapDeck(double z) {
    return 4.48 - .87 * smooth(.0, 10.5, std::abs(z)) - .46 * smooth(10.5, 19.5, std::abs(z));
}
// 44 ft chord, 12 ft rise. Use a true circular segment with separate
// wedge-shaped voussoirs and uneven courses above the outer ring.
constexpr double halfGap = 6.706, gapRise = 3.658;
constexpr double arcR = (halfGap * halfGap + gapRise * gapRise) / (2 * gapRise);
constexpr Paint schist{0x8d8876, weathered}, gneiss{0xaca291, weathered};
double outerArch(double z) {
    double r = arcR + 1.035;
    return gapRise - arcR + std::sqrt(std::max(0., r * r - z * z));
}
void gapArc(Builder& b, Grain& random) {
    constexpr int n = 43;
    double sweep = std::asin(halfGap / arcR);
    auto edge = [](double a, double h) {
        return Vec3{0., gapRise - arcR + (arcR + h) * std::cos(a), (arcR + h) * std::sin(a)};
    };
    for (int i = 0; i < n; i++) {
        double a = sweep * (2. * i / n - 1.), q = sweep * (2. * (i + 1) / n - 1.);
        auto a0 = edge(a, 0), q0 = edge(q, 0);
        b.quad(a0 - east * 3.16, a0 + east * 3.16, q0 + east * 3.16, q0 - east * 3.16,
               tint(schist, .64 + .20 * random()));
        for (double side : {-1., 1.}) {
            auto point = [&](Vec3 p) { return p + east * (3.16 * side); };
            Vec3 u = point(a0), v = point(q0), w = point(edge(q, 1.15)), z = point(edge(a, 1.15));
            auto face = [&](Paint p) {
                if (side > 0)
                    b.quad(u, z, w, v, p);
                else
                    b.quad(u, v, w, z, p);
            };
            face(mortar);
            auto skin = east * (side * (.082 + .036 * random()));
            auto p = tint(gneiss, .75 + .39 * random());
            double height = 1.006 + .058 * random();
            // Chamfered beds cast narrow shadows despite the deck's
            // low angle. Shift each radial joint slightly on either face.
            u = point(edge(a + .0014, .002)) + skin;
            v = point(edge(q - .0014, .002)) + skin;
            w = point(edge(q - .0006 - random() * .002, height)) + skin;
            z = point(edge(a + .0006 + random() * .002, height)) + skin;
            face(p);
            b.quad(u, u - skin, v - skin, v, tint(p, .75));
            b.quad(w, w - skin, z - skin, z, tint(p, 1.09));
            b.quad(v, v - skin, w - skin, w, tint(p, .82));
        }
    }
    // Keep the road above the open barrel. Solid abutments take over
    // from the spring at each end of the arch.
    constexpr double span = 11.59;
    for (int j = -40; j < 40; j++) {
        double a = span * j / 40, c = span * (j + 1) / 40;
        double y0 = gapDeck(a), y1 = gapDeck(c);
        strip(b, 0., 6.12, a, c, y0, y1, .39, {0x817a6e, weathered});
        for (double side : {-1., 1.}) {
            auto p = [&](double z, double h) { return Vec3{side * 3.14, h, z}; };
            auto bed = [](double z) {
                return std::abs(z) < halfGap ? std::max(0., outerArch(z) - .35) : -.86;
            };
            b.quad(p(a, bed(a)), p(c, bed(c)), p(c, y1 + 1.12), p(a, y0 + 1.12), tint(mortar, .89));
            strip(b, side * 2.8, .68, a, c, y0 + 1.13, y1 + 1.13, 1.27, schist);
            strip(b, side * 2.35, .28, a, c, y0 + .065, y1 + .065, .132, gneiss);
            strip(b, side * 2.16, .125, a, c, y0 + .031, y1 + .031, .076, {0x746f62, weathered});
        }
    }
    for (double end : {-1., 1.}) {
        b.box({0., 1.05, end * (span + halfGap) * .5}, 6.25, 4.36, span - halfGap, schist);
        for (int j = 0; j < 10; j++) {
            double a = span + j * .8, c = a + .8;
            double m = end * a, n = end * c;
            if (end < 0.)
                std::swap(m, n);
            strip(b, 0., 5.11, m, n, gapDeck(m), gapDeck(n), 2.92, {0x817a6e, weathered});
        }
    }
}
// The coping follows the rise of the footpath. The masonry below
// consists of irregular courses interrupted by the radial arch stones.
void gapStones(Builder& b, double side, Grain& random) {
    double end = 11.62;
    for (int band = 0; band < 12; band++) {
        double z = -end;
        while (z < end - .15) {
            double next = std::min(end, z + .49 + .98 * random());
            auto course = [](double d, int j) {
                return gapDeck(d) + 1.11 - .422 * j + (j ? .053 * std::sin(1.4 * d + j * 3.4) : 0.);
            };
            auto top = [&](double d) { return course(d, band) - .017; };
            auto floor = [&](double d) { return std::max(course(d, band + 1), outerArch(d) - .033); };
            auto above = [&](double d) { return top(d) - outerArch(d) > .056; };
            double a = z + .011, c = next - .011;
            // Clip a block ending on the arch to the radial shoulder.
            // Leaving the hidden corner at full width produces a thin
            // triangular overhang across the exposed voussoirs.
            if (above(a) != above(c)) {
                double lo = a, hi = c;
                for (int j = 0; j < 9; j++) {
                    double mid = .5 * (lo + hi);
                    if (above(lo) == above(mid))
                        lo = mid;
                    else
                        hi = mid;
                }
                if (above(a))
                    c = lo;
                else
                    a = hi;
            }
            double h0 = top(a), h1 = top(c);
            auto y0 = floor(a), y1 = floor(c);
            if (std::max(h0, h1) > .03 && c - a > .064 && above(a) && above(c)) {
                double dx = side * (3.186 + .048 * random());
                auto stone = tint(schist, .72 + .45 * random());
                Vec3 u{dx, y0, a}, v{dx, y1, c}, w{dx, h1, c}, q{dx, h0, a};
                if (side < 0) {
                    std::swap(u, v);
                    std::swap(w, q);
                }
                u.z += .04 * (random() - .5);
                w.z += .04 * (random() - .5);
                auto inset = east * (side * .12);
                b.quad(u, q, w, v, stone);
                b.quad(u, v, v - inset, u - inset, tint(stone, .73));
                b.quad(q, q - inset, w - inset, w, tint(stone, 1.08));
                b.quad(w, w - inset, v - inset, v, stone);
                b.quad(u, u - inset, q - inset, q, stone);
            }
            z = next;
        }
    }
    for (int j = -17; j < 17; j++) {
        double a = j * end / 17 + .006, c = (j + 1) * end / 17 - .006;
        auto p = tint(gneiss, .88 + .21 * random());
        strip(b, side * 2.84, .83, a, c, gapDeck(a) + 1.249, gapDeck(c) + 1.249, .146, p);
    }
}
void ivy(Builder& b, double side, double z, double amount, Grain& random) {
    double y = gapDeck(z) + 1.24 + .09 * random();
    double len = std::min(y - outerArch(z) + .27, y + .07);
    double count = std::max(2., std::ceil(amount * len / .154));
    Vec3 root{3.22 * side, y, z};
    for (int j = 0; j < count; j++) {
        auto base = root;
        root.y -= .156;
        root.z += .152 * (random() - .51);
        root.x = side * (3.277 + .052 * std::sin(j * .81));
        auto v = south * (.12 + .11 * random());
        auto axis = east * (.163 * side);
        auto core = tint(leaf, .48 + .33 * random());
        core.finish = creeper;
        core.rgb |= (1u + uint32_t(194 * random())) << 24;
        b.quad(base + v, base - v, root - v, root + v, core);
        for (int k = 0; k < 6; k++) {
            auto point = root + v * (1.52 - 3. * random());
            auto reach = .108 + .128 * random();
            auto a = point + axis * (.18 + .79 * random()) + south * (reach * (random() - .5));
            auto u = up * (reach * .53);
            auto edge = south * (reach * .67);
            auto c = tint(leaf, .65 + .42 * random());
            c.finish = creeper;
            c.rgb |= (1u + uint32_t(254 * random())) << 24;
            b.triangle(point + u * 1.38, a - edge, a - u * .61, c);
            b.triangle(point + u * 1.38, a + edge, a - u * .61, tint(c, .91));
        }
    }
}
void gapstow(Builder& b) {
    Grain random{67641};
    gapArc(b, random);
    for (double side : {-1., 1.}) {
        gapStones(b, side, random);
        for (double end : {-1., 1.}) {
            b.box({2.84 * side, 4.15, 11.64 * end}, .96, 1.71, .94, schist);
            b.box({2.84 * side, 5.01, 11.64 * end}, 1.04, .21, 1.06, gneiss);
            for (int i = 0; i < 7; i++) {
                double z = end * (7.18 + 1.18 * i);
                double terrain = .15 + .24 * i;
                double size = .52 + .86 * random();
                auto x = 3.44 + 1.4 * random();
                if (i % 2 == 0 || i == 1 || i == 3)
                    bank(b, side * x, z, terrain, size, random);
                else
                    boulder(b, {side * x, terrain, z}, 1.2 * size, size, .87 * size, random);
            }
            double veil = .22 + .68 * random();
            for (int i = 0; i < 25; i++) {
                double z = 11.41 - .38 * i + .11 * random();
                double taper = smooth(.82 + 2. * veil, 6.44, z);
                double growth =
                    std::clamp(veil + .25 * std::sin(1.24 * z + side) + .32 * random(), .03, 1.05);
                if (random() > .21 || z > 9.6)
                    ivy(b, side, end * z, growth * taper, random);
            }
        }
    }
}

constexpr Geo theLake{40.77578, -73.97159, 0}, thePond{40.7668312, -73.9737643, 0};
constexpr Sight sites[]{
    {"Bow Bridge", "New York", {40.7757581, -73.9717676, 4.26}, 4., 36., -31., 0., bow, true, theLake},
    {"Gapstow Bridge",
     "New York",
     {40.7669265, -73.9738312, 5.72},
     5.8,
     19.,
     62.,
     0.,
     gapstow,
     true,
     thePond},
    {"Bethesda Fountain",
     "New York",
     {40.7743156, -73.9708331, 9.47},
     25.,
     26.,
     15.1,
     0.,
     fountain,
     false,
     theLake},
    {"Bethesda Terrace",
     "New York",
     {40.77375378, -73.97104668, 9.5},
     24.,
     44.,
     15.1,
     0.,
     terrace,
     false,
     theLake},
    {"Loeb Boathouse",
     "New York",
     {40.7753296, -73.9687425, 14.35},
     34.,
     38.,
     -13.,
     0.,
     boathouse,
     false,
     theLake},
};
constexpr auto& bowSite = sites[0];
constexpr auto& gapSite = sites[1];
constexpr auto& fountainSite = sites[2];
constexpr auto& boathouseSite = sites[4];
constexpr TileKey southPark{14, 4825, 6156};
Vec3 local(const Sight& site, Geo at) {
    auto a = site.angle * rad;
    double c = std::cos(a), s = std::sin(a);
    double x = (at.lon - site.at.lon) * rad * radius * std::cos(site.at.lat * rad);
    double z = (site.at.lat - at.lat) * rad * radius;
    return {c * x + s * z, 0, c * z - s * x};
}
bool near(Geo at) {
    return std::abs(at.lat - 40.7715) < .006 && std::abs(at.lon + 73.9715) < .005;
}
} // namespace
std::span<const Sight> centralParkLandmarks() {
    return sites;
}
bool centralParkMasonry(Geo at) {
    if (!near(at))
        return false;
    auto p = local(bowSite, at);
    if ((std::abs(p.x) < 3.8 && std::abs(p.z) < 23.) || (std::abs(p.x) < 2.51 && std::abs(p.z) < 36.))
        return true;
    p = local(gapSite, at);
    if ((std::abs(p.x) < 5.1 && std::abs(p.z) < 13.) || (std::abs(p.x) < 2.76 && std::abs(p.z) < 19.63))
        return true;
    p = local(fountainSite, at);
    if (std::hypot(p.x, p.z) < 26. || (std::abs(p.x) < 24.2 && p.z > -23.3 && p.z < 64.) ||
        (std::abs(p.x) < 19. && p.z >= 64. && p.z < 111.))
        return true;
    p = local(boathouseSite, at);
    return (std::abs(p.z) < 30.9 && p.x >= -20.45 && p.x < (p.z < .0 ? 18.4 : 8.3)) ||
           (p.x < -18.7 && p.x > -50. && std::abs(p.z - 29. + (p.x + 19.) * .395) < 2.46);
}
std::optional<ParkWalk> centralParkWalk(Geo at) {
    if (!near(at))
        return {};
    auto p = local(bowSite, at);
    if (std::abs(p.x) < 2.37 && std::abs(p.z) < 35.8)
        return ParkWalk{theLake, bowDeck(p.z)};
    p = local(gapSite, at);
    if (std::abs(p.x) < 2.6 && std::abs(p.z) < 19.5)
        return ParkWalk{thePond, gapDeck(p.z)};
    p = local(fountainSite, at);
    if (auto h = park::terraceWalk(p.x, p.z))
        return ParkWalk{theLake, *h};
    p = local(boathouseSite, at);
    if (auto h = park::boathouseWalk(p.x, p.z))
        return ParkWalk{theLake, *h};
    return {};
}
std::vector<WalkRoute> centralParkRoutes(const VectorTile& tile) {
    if (tile.key != southPark)
        return {};
    // These loops stay on the actual decks and around the plaza, wholly
    // inside the landmark exclusion zones used by generic pavement walks.
    std::vector<WalkRoute> paths;
    auto add = [&](const Sight& site, double x0, double z0, double x1, double z1, unsigned people,
                   unsigned waiting = 0u) {
        auto a = site.angle * rad;
        auto c = std::cos(a), s = std::sin(a);
        auto parallel = rad * radius * std::cos(tile.origin.lat * rad);
        auto originX = (site.at.lon - tile.origin.lon) * parallel;
        auto originZ = (tile.origin.lat - site.at.lat) * radius * rad;
        auto scale = std::cos(tile.origin.lat * rad) / std::cos(site.at.lat * rad);
        double dx = x1 - x0, dz = z1 - z0;
        auto ax = (c * dx - s * dz) * scale, az = c * dz + s * dx;
        auto length = std::hypot(ax, az);
        auto id = 0xacdc0001u + uint32_t(paths.size()) * 65537u;
        Point at{float(originX + (x0 * c - z0 * s) * scale), float(originZ + z0 * c + x0 * s)};
        paths.push_back({at,
                         {float(ax / length), float(az / length)},
                         float(length),
                         .95f + .082f * (id % 5),
                         id,
                         people,
                         waiting,
                         true,
                         people > 4});
    };
    add(bowSite, 0, -22., 0, 22., 9, 5);
    add(gapSite, 0, -13.9, 0, 13.9, 5, 4);
    const auto& court = fountainSite;
    add(court, -6.8, -18.49, 6.8, -18.49, 5, 4);
    add(court, -6.9, 18.76, 6.91, 18.76, 4, 9);
    add(court, -1.09, 22.52, -1.09, 84.83, 11, 2);
    for (double side : {-1., 1.}) {
        add(court, side * 18.72, -7., side * 18.72, 7.32, 4, 5);
        add(court, side * 9.45, 16.67, side * 16.36, 9.53, 3, 4);
        add(court, side * 16.46, -9.48, side * 9.37, -16.14, 3, 1);
        add(court, side * 6.16 - 1.09, 29.62, side * 6.16 - 1.09, 84.4, 7, 5);
        add(court, side * 17.48 - 1.09, 26.49, side * 17.48 - 1.09, 37.6, 2, 5);
    }
    add(boathouseSite, -10.233, -8.86, -10.233, 27.15, 4, 1);
    return paths;
}
void fitCentralPark(VectorTile& tile) {
    if (tile.key != southPark)
        return;
    auto scale = rad * radius * std::cos(tile.origin.lat * rad);
    // Remove the mapped fountain basin before lake connected components
    // are measured. Its elevated pool and coping are explicit geometry.
    constexpr int n = vectorGroundSide;
    if (tile.ground.size() == 4 * n * n && tile.span > 0.) {
        auto x0 = (fountainSite.at.lon - tile.origin.lon) * scale;
        auto z0 = (tile.origin.lat - fountainSite.at.lat) * rad * radius;
        auto step = tile.span / n;
        auto c = std::cos(fountainSite.angle * rad), s = std::sin(fountainSite.angle * rad);
        for (int row = 0; row < n; row++) {
            double z = (row + .5 - n * .5) * step - z0;
            if (z < -30. || z > 120.)
                continue;
            for (int col = 0; col < n; col++) {
                double x = (col + .5 - n * .5) * step - x0;
                auto i = row * n + col;
                if (std::abs(x) > 61.)
                    continue;
                double u = c * x + s * z + 1.09, v = c * z - s * x;
                if (std::abs(u) < 23.6 && v > 0. && v < 106.)
                    tile.ground[4 * i + 2] = 0;
                if (x * x + z * z > 18. * 18.)
                    continue;
                tile.ground[4 * i + 1] = tile.ground[4 * i + 2] = 0;
                if (tile.channels.size() == n * n)
                    tile.channels[i] = 0;
                if (tile.basins.size() == n * n)
                    tile.basins[i] = 0;
            }
        }
    }
    std::erase_if(tile.trees, [&](const auto& tree) {
        auto p = tree.center;
        return centralParkMasonry({tile.origin.lat - p.z / (radius * rad), tile.origin.lon + p.x / scale, 0});
    });
}
} // namespace frog
