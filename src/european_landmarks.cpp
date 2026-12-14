#include "city_landmarks.hpp"
#include "clock_hands.hpp"
#include "westminster.hpp"
#include "observation_wheel.hpp"

#include <algorithm>
#include <iterator>

namespace frog {
namespace {
using namespace architecture;
constexpr Vec3 east{1, 0, 0}, south{0, 0, 1};
constexpr Paint ashlar{0xc6b9a2}, trim{0xe0d4be}, recess{0x897c69}, slate{0x465365, steel}, shadow{0x253038},
    lead{0x6f7c83, steel}, gold{0xe3ae45, steel}, skyGlass{0x56869a, glass}, midnight{0x253d53, glass},
    warm{0xffc46e, lamp};

Vec3 mix(Vec3 a, Vec3 b, double t) {
    return a + (b - a) * t;
}

// The ends of these light struts are embedded in other members. A four-sided
// profile keeps both faces visible through open structures at flight scales.
void bar(Builder& b, Vec3 a, Vec3 c, double width, Paint paint) {
    b.tube(a, c, width * .63, paint, 4);
}

void rectangle(Builder& b, Vec3 center, Vec3 normal, double width, double height, Paint paint) {
    b.panel(center, cross(up, normal) * (width * .5), up * (height * .5), paint);
}

// Radially faceted masonry and spires. Closing a taper to a point with a
// triangle fan avoids a collapsed quad at the tip.
void spindle(Builder& b, Vec3 base, double height, double r, double tip, Paint p, int sides = 12) {
    Vec3 cap = base + up * height;
    for (int i = 0; i < sides; ++i) {
        auto a = ring(2 * pi * i / sides), c = ring(2 * pi * (i + 1) / sides);
        if (tip == 0)
            b.triangle(base + a * r, base + c * r, cap, p);
        else
            b.quad(base + a * r, base + c * r, cap + c * tip, cap + a * tip, p);
    }
}

constexpr Paint bronze{0x8b796c, steel}, umber{0x5e514b, steel}, copper{0xbba28c, steel},
    umbra{0x3b3434, steel}, lift{0x7c5242, steel}, champagne{0xffad48, lamp};

// A pair of chords laced back and forth along an inclined face.
void lattice(Builder& b, Vec3 a, Vec3 c, Vec3 face, double width, int bays, Paint paint) {
    auto u = unit(cross(c - a, face)) * (width * .5);
    bar(b, a + u, c + u, .32 * width, paint);
    bar(b, a - u, c - u, .32 * width, paint);
    Vec3 prev = a - u;
    for (int j = 1; j <= bays; ++j) {
        auto p = mix(a, c, double(j) / bays) + u * (j % 2 ? 1. : -1.);
        bar(b, prev, p, .19 * width, umber);
        prev = p;
    }
}

void eiffelLegs(Builder& b) {
    struct Level {
        double y, r, side;
    };
    constexpr Level sections[]{{4.2, 58.2, 15},      {16.3, 52.76, 15},     {28.4, 47.32, 15},
                               {40.5, 41.88, 15},    {52.6, 36.44, 15},     {57.63, 34.18, 14.6},
                               {68.7, 29.55, 13.68}, {79.2, 25.56, 12.8},   {89.1, 22.25, 12.1},
                               {98.5, 19.6, 11.45},  {107.3, 17.54, 10.93}, {115.73, 15.85, 10.41}};
    for (double x : {-1., 1.})
        for (double z : {-1., 1.}) {
            Vec3 axis{x, 0, z}, foot = axis * 50.7;
            b.box(foot - up * 2.55, 23.6, 9.7, 23.6, ashlar);
            b.taper(foot + up * 2.3, foot + up * 4.2, 23.6, 23.6, 20., 20., pier);
            b.box(foot + up * 4.2, 20.6, .55, 20.6, pierEdge);
            for (int k = 0; k < 4; k++) {
                auto n = ring(k * pi / 2), t = cross(up, n);
                b.beam(foot + (n - t) * 11.91 + up * 2., foot + (n + t) * 11.91 + up * 2., .53, .38, trim);
                auto socket = foot + (n + t) * 7.5;
                b.box(socket + up * 4.76, 2.25, 1.1, 2.25, umber);
                b.box(socket + up * 5.36, 2.52, .21, 2.52, bronze);
                auto entry = foot + n * 11.82 + up * .9;
                rectangle(b, entry, n, 5.4, 2.25, shadow);
                for (int j = -3; j <= 3; j++)
                    bar(b, entry + t * (j * .77) - up, entry + t * (j * .77) + up, .14, lead);
            }
            for (size_t i = 1; i < std::size(sections); ++i) {
                auto lo = sections[i - 1], hi = sections[i];
                auto a = axis * (lo.r - lo.side * .5) + up * lo.y,
                     c = axis * (hi.r - hi.side * .5) + up * hi.y;
                // Inclined lift guides and their service spine inside each leg.
                b.beam(a, c, 2.6, 1.95, umbra);
                for (double s : {-1., 1.}) {
                    auto u = Vec3{z, 0, -x} * (s * 1.31);
                    b.beam(a + u, c + u, .37, 2.85, lift);
                    if (i == 2 || i == 8)
                        b.beam(mix(a, c, .18) + u, mix(a, c, .68) + u, 1.16, 2.42, bronze);
                }
                for (int k = 0; k < 4; k++) {
                    Vec3 n = ring(k * pi / 2), t = cross(up, n);
                    Vec3 left = a + (n - t) * (lo.side * .5), right = a + (n + t) * (lo.side * .5);
                    Vec3 tl = c + (n - t) * (hi.side * .5), tr = c + (n + t) * (hi.side * .5);
                    auto outward = unit(cross(t, tl - left));
                    double w = i <= 5 ? 1.2 : .96;
                    b.beam(left, tl, w, w, umber);
                    bar(b, left + n * (w * .51), tl + n * (w * .51), .65, copper);
                    b.beam(left, right, .6, .56, bronze);
                    // Offset the two diagonals in depth so that their open webs
                    // cross cleanly, even when seen along the station line.
                    lattice(b, left + outward * .2, tr + outward * .2, outward, w * .68, 5, bronze);
                    lattice(b, right - outward * .2, tl - outward * .2, outward, w * .68, 5, umber);
                    auto lm = (left + tl) * .5, rm = (right + tr) * .5;
                    bar(b, lm, rm, .3, bronze);
                    bar(b, lm, (left + right) * .5, .22, copper);
                    bar(b, rm, (left + right) * .5, .22, copper);
                    bar(b, lm, (tl + tr) * .5, .22, bronze);
                    bar(b, rm, (tl + tr) * .5, .22, bronze);
                    if (i <= 5) {
                        auto lip = n * .35 + up * .68;
                        bar(b, left + lip, right + lip, .19, copper);
                        for (int j = 0; j < 7; j++)
                            bar(b, mix(left, right, j / 7.) + lip, mix(left, right, (j + 1) / 7.), .17,
                                umber);
                    }
                }
            }
        }
}

void eiffelArches(Builder& b) {
    for (int k = 0; k < 4; ++k) {
        Vec3 n = ring(k * pi / 2), t = cross(up, n);
        // Keep all three curves on the incline of the outer ironwork. The
        // inner chord describes a 74 m arch in elevation.
        auto face = [&](double x, double y) { return t * x + up * y + n * (58.7 - .4496 * (y - 4.2)); };
        constexpr int bays = 52;
        auto arc = [&](int i, double radius) {
            double a = pi * (.079 + .842 * i / bays);
            return face(-std::cos(a) * radius, 10.5 + std::sin(a) * radius);
        };
        // Scalloped spandrels around each arch, visible from the Champ de Mars.
        for (int i = 10; i < bays - 10; ++i) {
            auto a = arc(i, 37.24), c = arc(i + 1, 37.24), prev = a;
            for (int j = 1; j <= 5; ++j) {
                double angle = pi * j / 5.;
                auto p = mix(a, c, .5 - .5 * std::cos(angle)) + (up - n * .45) * (1.66 * std::sin(angle));
                bar(b, prev, p, .22, copper);
                prev = p;
            }
        }
        for (int i = 0; i < bays; ++i) {
            Vec3 a = arc(i, 37), c = arc(i + 1, 37), d = arc(i, 39.65), e = arc(i + 1, 39.65);
            b.beam(a, c, 1.44, .92, umber);
            b.beam(d, e, .85, .6, bronze);
            bar(b, a + n * .72, c + n * .72, .29, copper);
            bar(b, a, d, .32, bronze);
            if (i < 10 || i >= bays - 10) {
                bar(b, a, e, .32, bronze);
                bar(b, c, d, .27, umber);
            }
            bar(b, (a + d) * .5, (c + e) * .5, .24, copper);
            if (i % 2 == 0 && std::abs(dot(d, t)) < 34.75) {
                auto point = face(dot(d, t), 50.68);
                bar(b, d, point, .29, bronze);
                if (std::abs(dot(d, t)) < 31. && d.y < 49.2) {
                    double toward = i < bays / 2 ? 1. : -1.;
                    bar(b, d, point + t * (toward * 3.6), .26, bronze);
                    bar(b, d, point - t * (toward * 3.6), .25, umber);
                }
                b.tube(a + n * .91, c + n * .91, .084, champagne, 4);
            }
        }
    }
}

void eiffelGallery(Builder& b, double y, double r, int bays, bool first) {
    double truss = first ? 7.16 : 5.15, inside = first ? 11.3 : 0.;
    if (!first)
        b.box(up * (y - .35), 2 * r, .7, 2 * r, umber);
    for (int k = 0; k < 4; ++k) {
        auto n = ring(k * pi / 2), t = cross(up, n);
        Vec3 edge = up * y + n * r;
        // Mitered mezzanine with an open court at the first stage.
        if (first) {
            auto p = up * (y - .44) + n * ((r + inside) * .5);
            b.box(p, k % 2 ? 2 * r : r - inside, .88, k % 2 ? r - inside : 2 * inside, umber);
            bar(b, (n + t) * inside + up * (y + 1.35), (n - t) * inside + up * (y + 1.35), .2, zinc);
        }
        b.beam(edge - t * r, edge + t * r, 1.08, .74, bronze);
        for (double h : {-truss, -truss + .85, -.76, 1.36, first ? 6.13 : 4.36}) {
            Vec3 p = edge + up * h;
            b.beam(p - t * r, p + t * r, h > 2. ? 2.54 : .72, h > 2. ? .61 : (h > 0 ? .23 : .51),
                   h > 2. ? umbra : copper);
            if (h > 2.)
                b.beam(p - t * r + n * 1.3, p + t * r + n * 1.3, .23, .15, bronze);
        }
        auto outer = edge + n * .37;
        bar(b, outer - t * r - up * .39, outer + t * r - up * .39, .15, champagne);
        for (int i = 0; i < bays; ++i) {
            auto a = edge + t * (r * (2. * i / bays - 1)), c = a + t * (2 * r / bays);
            bar(b, a - up * truss, a + up * 1.36, .31, bronze);
            bar(b, a - up * truss, c - up * .78, .4, bronze);
            bar(b, a - up * .78, c - up * truss, .4, umber);
            bar(b, a - up * truss, a - up * truss - n * (r - inside), .39, umber);
            bar(b, a - up * .66, a + n * .24 - up * (truss - .45), .18, copper);
            Vec3 sill = a - n * 1.35;
            bar(b, sill, sill + up * (first ? 6.13 : 4.36), .32, umber);
            bar(b, sill + up * 3.65, sill + t * (2 * r / bays) + up * 3.65, .28, bronze);
            if (i > 0 && i + 2 < bays)
                bar(b, sill + up * 2.35, sill + up * 3.65 + t * (r / bays), .23, bronze);
        }
        if (first) {
            auto crown = edge - n * 1.35 + up * 2.01;
            for (int j = 0; j < bays; ++j) {
                auto prev = crown + t * (r * (2. * j / bays - 1.));
                for (int v = 1; v <= 5; v++) {
                    auto p = crown + t * (r * ((2. * j + 1 - std::cos(pi * v / 5)) / bays - 1.)) +
                             up * (1.52 * std::sin(pi * v / 5));
                    bar(b, prev, p, .19, copper);
                    prev = p;
                }
            }
        }
        if (first) {
            auto fascia = edge + n * .26;
            b.beam(fascia - t * r - up * 1.22, fascia + t * r - up * 1.22, .65, 1.68, umbra);
            for (int i = 0; i < 24; ++i) {
                auto p = fascia + n * .36 + t * (r * ((2. * i + 1.) / 24. - 1.)) - up * 1.22;
                rectangle(b, p, n, 2.33, .16, copper);
            }
        }
        auto mid = edge - n * (first ? 10. : 6.) + up * 2.18;
        double w = first ? 27 : 21, d = first ? 11 : 7;
        b.box(mid, k % 2 ? w : d, 4.18, k % 2 ? d : w, midnight);
        b.box(mid + up * 2.2, k % 2 ? w + 1.2 : d + 1.2, .4, k % 2 ? d + 1.2 : w + 1.2, bronze);
        for (double side : {-1., 1.}) {
            auto low = mid + t * (side * 8.1) + up * 2.4;
            for (int j = -3; j <= 3; ++j) {
                auto p = low + n * (j * .89);
                b.beam(p - t * 2.9, p + t * 2.9, .45, .24, lead);
            }
        }
        for (int j = -6; j <= 6; ++j) {
            auto col = mid + n * (d * .5) + t * (j * w / 12);
            b.box(col, .3, 4.4, .3, copper);
        }
    }
}

void eiffel(Builder& b) {
    // A low pavilion adjoins the southeast footing. Its estimated height
    // in the map can otherwise put an apartment block in front of the leg.
    Vec3 pavilion{49., 0., 85.5};
    b.box(pavilion - up * 1.25, 14.55, 9.25, 46.3, midnight);
    b.box(pavilion + up * 3.55, 16.85, .54, 48.1, lead);
    for (int j = -6; j <= 6; j++) {
        auto p = pavilion + south * (j * 3.79);
        b.box(p + up * 3.88, 16.44, .17, .27, zinc);
        for (double x : {-7.3, 7.3})
            b.box(p + east * x, .36, 6.88, .32, iron);
    }
    eiffelLegs(b);
    eiffelArches(b);
    eiffelGallery(b, 57.63, 35.35, 17, true);
    eiffelGallery(b, 115.73, 20.46, 10, false);
    // The four legs become one tapering box between the second and third
    // decks. Cubic falloff preserves a narrow, nearly vertical final stage.
    constexpr double low = 115.73, high = 276.13;
    auto width = [](double y) {
        double t = (high - y) / (high - low);
        return 5. + 2.66 * t + 8.19 * t * t * t;
    };
    b.box(up * 196., 3.05, 161., 3.05, umbra);
    for (int k = 0; k < 4; k++) {
        auto n = ring(k * pi / 2), t = cross(up, n);
        constexpr Paint ironwork{0x948479, steel}, rib{0xb7a797, steel};
        auto guide = n * 1.65;
        b.beam(guide + up * low, guide + up * high, .45, .45, lift);
        constexpr int levels = 15;
        for (int i = 0; i < levels; i++) {
            auto level = [](int j) {
                double t = double(j) / levels;
                return low + (high - low) * t * (1.34 - .34 * t);
            };
            auto y = level(i), h = level(i + 1), r = width(y), s = width(h);
            auto a = (n - t) * r + up * y, c = (n + t) * r + up * y, d = (n - t) * s + up * h,
                 e = (n + t) * s + up * h;
            b.beam(a, d, 1., 1., ironwork);
            b.beam(a, c, .49, .53, umber);
            bar(b, a + n * .36 + up * .64, c + n * .36 + up * .64, .21, copper);
            lattice(b, a + n * .22, e + n * .22, n, .72, 6, rib);
            lattice(b, c - n * .22, d - n * .22, n, .72, 6, ironwork);
            auto bottom = (a + c) * .5, top = (d + e) * .5, l = (a + d) * .5, rim = (c + e) * .5;
            bar(b, l, rim, .38, bronze);
            bar(b, bottom, l, .32, copper);
            bar(b, bottom, rim, .32, copper);
            bar(b, top, l, .32, bronze);
            bar(b, top, rim, .32, bronze);
            bar(b, bottom, top, .28, umber);
            if (i % 2 == 0)
                bar(b, bottom, guide + up * y, .58, umber);
            if (i < 4 || i == 9 || i == 14)
                b.tube(a + (n - t) * .55, d + (n - t) * .55, .105, champagne, 4);
        }
        auto corner = (n + t);
        b.beam(corner * 5. + up * 266., corner * 8.66 + up * 275., .66, .66, bronze);
        b.beam(n * 5.3 + up * 267., n * 8.66 + up * 275., .57, .57, bronze);
        b.beam(corner * 7.65 + up * 280., corner * 3. + up * 298., .75, .75, bronze);
        for (int j = -5; j <= 5; j++) {
            auto p = n * 8.28 + t * (j * 1.58) + up * 276.;
            bar(b, p, p + up * 5.2, .28, copper);
        }
    }
    b.taper(up * 271.8, up * 275.98, 12., 12., 18.25, 18.25, bronze);
    b.box(up * 278., 16.5, 4.6, 16.5, midnight);
    b.box(up * 280.76, 17.66, 1.35, 17.66, umber);
    b.box(up * 282.6, 13.1, 2.47, 13.1, skyGlass);
    b.tube(up * 283.7, up * 296.8, 3.56, umber, 16, true);
    for (double h : {285., 288., 291., 294., 298.}) {
        b.tube(up * h, up * (h + .74), h < 294 ? 5.85 : 4.62, bronze, 20, true);
        b.tube(up * (h + .76), up * (h + 1.45), 3.94, copper, 18);
    }
    b.tube(up * 296., up * 300.51, 3.12, midnight, 16, true);
    b.tube(up * 300.5, up * 313, 1.59, iron, 10, true);
    b.tube(up * 313, up * 324, .98, zinc, 10, true);
    b.tube(up * 324, up * 329.72, .44, whiteSteel, 8, true);
    for (int i = 0; i < 9; ++i) {
        double y = 301. + 2.46 * i;
        b.tube(up * y, up * (y + .66), i < 5 ? 2.17 : 1.32, i % 2 ? whiteSteel : vermilion, 8, true);
    }
    b.box(up * 329.75, .7, .5, .7, redLight);
}

// Open vault with separate faces and a continuous soffit. The shoulders
// meet a solid lintel at 'height' above the spring line.
void vault(Builder& b, Vec3 spring, Vec3 n, double radius, double rise, double height, double depth,
           bool pointed, double bead, Paint wall = ashlar) {
    auto t = cross(up, n), outside = n * (depth * .5);
    constexpr int segments = 20;
    auto point = [&](int j) {
        double a = pi * (double(j) / segments - .5), x = std::sin(a);
        double y = std::cos(a);
        if (pointed)
            y *= std::sqrt((1. + .17 * std::abs(x)) / (1. + std::abs(x)));
        return spring + t * (radius * x) + up * (rise * y);
    };
    for (int j = 0; j < segments; ++j) {
        auto a = point(j), c = point(j + 1), at = a + up * (spring.y + height - a.y),
             ct = c + up * (spring.y + height - c.y);
        b.quad(a + outside, c + outside, ct + outside, at + outside, wall);
        b.quad(c - outside, a - outside, at - outside, ct - outside, wall);
        b.quad(a - outside, c - outside, c + outside, a + outside, j % 2 ? recess : pier);
        for (double s : {-1., 1.}) {
            auto f = outside * s;
            b.beam(a + f, c + f, bead, bead, j % 2 ? trim : pierEdge);
        }
    }
}

// Recessed windows seen in profile as well as head on.
void lancet(Builder& b, Vec3 sill, Vec3 n, double width, double height, Paint pane = shadow) {
    Vec3 t = cross(up, n), r = t * (width * .5), p = sill + n * .04;
    auto top = p + up * height, spring = p + up * (height - .68 * width);
    auto a = spring - r, c = spring + r, d = top - up * (width * .28);
    b.quad(p - r, p + r, c, a, pane);
    b.triangle(a, c, d, pane);
    for (double sign : {-1., 1.}) {
        auto u = r * sign;
        auto m = top + u * .66 - up * (.25 * width);
        if (sign > 0) {
            b.triangle(c, m, d, pane);
            b.triangle(m, top, d, pane);
        } else {
            b.triangle(m, a, d, pane);
            b.triangle(top, m, d, pane);
        }
        bar(b, p + u, spring + u, .11 * width, trim);
        bar(b, spring + u, m, .11 * width, trim);
        bar(b, m, top, .11 * width, trim);
    }
    bar(b, p + n * .035, top + n * .035, width * .072, ashlar);
    bar(b, p - r, p + r, .14 * width, trim);
}

constexpr Paint chain{0x237dad, steel}, marine{0x215673, steel}, powder{0x80b7ca, steel},
    chalk{0xe5e3da, steel}, granite{0xada89e}, bridgeStone{0xaaa296}, bridgeTrim{0xc5bcac},
    cutwater{0x8a8379}, blueRoof{0x425a69, steel}, crimson{0xbc3c32, steel};
constexpr double deckHeight = 13.5, pierZ = 41.3, gateZ = 138.7;
double bridgeElevation(double z) {
    double d = std::abs(z);
    if (d <= 51.6)
        return deckHeight;
    if (d < 138.7)
        return deckHeight - (d - 51.6) * .023;
    return 11.4967 - (d - 138.7) * (z < 0 ? .052 : .078);
}
void deckSegment(Builder& b, double z, double next) {
    double y = bridgeElevation(z), h = bridgeElevation(next);
    auto p = Vec3{0, y, z}, q = Vec3{0, h, next};
    auto crossSection = [&](double x, double offset = 0.) { return Vec3{x, offset, 0}; };
    auto strip = [&](double x, double w, double lift, double thickness, Paint paint) {
        auto s = crossSection(x, lift - .5 * thickness);
        b.beam(p + s, q + s, w, thickness, paint);
    };
    strip(0, 18.8, -.04, 1.33, granite);
    strip(0, 10.75, 0., .19, road);
    for (double x : {-1., 1.}) {
        strip(7.32 * x, 3.9, .18, .49, ashlar);
        strip(5.38 * x, .19, .26, .35, trim);
        strip(5.02 * x, .14, .035, .046, chalk);
        strip(9.3 * x, .39, .41, .68, chain);
        strip(9.3 * x, .29, 1.43, .19, marine);
        strip(9.3 * x, .22, 1.52, .13, chalk);
        strip(9.43 * x, .37, -.46, .99, marine);
        strip(9.44 * x, .48, -1.22, .32, chain);
        int count = std::max(1, int(std::ceil((next - z) / 3.25)));
        for (int i = 0; i < count; ++i) {
            auto start = p + crossSection(9.3 * x, .38), end = q + crossSection(9.3 * x, .38);
            auto a = mix(start, end, double(i) / count), c = mix(start, end, (i + 1.) / count);
            bar(b, a, a + up, .23, chain);
            bar(b, a, c + up, .143, powder);
            bar(b, c, a + up, .143, chalk);
        }
    }
    if (std::abs(z) < 51.6 || std::abs(next) < 51.6) {
        double v = 1.55 + std::abs(z) * .053, w = 1.55 + std::abs(next) * .053;
        for (double sign : {-1., 1.}) {
            auto u = east * (sign * 8.7), a = p + u - up * v, c = q + u - up * w;
            b.beam(a, c, .81, .54, chain);
            b.beam(a, p + u - up, .56, .44, marine);
            bar(b, a, q + u - up, .37, powder);
            bar(b, c, p + u - up, .37, marine);
        }
    }
}

void deck(Builder& b) {
    constexpr double cuts[]{-181, -163, -138.7, -51.6, -41.3, -30.6, -22.95, -15.3, -7.65, 0,
                            7.65, 15.3, 22.95,  30.6,  41.3,  51.6,  138.7,  163,   181};
    for (size_t i = 1; i < std::size(cuts); i++)
        deckSegment(b, cuts[i - 1], cuts[i]);
    for (int i = -28; i <= 28; i++) {
        auto z = 6.25 * i;
        b.box({0, bridgeElevation(z) + .032, z}, .165, .056, 2.84, chalk);
    }
    for (double x : {-9.18, 9.18})
        for (int s : {-1, 1}) {
            for (double d : {17., 29., 56., 73., 90., 107., 124., 153.}) {
                Vec3 p{x, bridgeElevation(s * d), s * d};
                b.tube(p, p + up * 4., .109, marine, 6);
                b.tube(p, p + up * 1.76, .21, chain, 6);
                b.box(p + up * 4.2, .57, .84, .57, lampLight);
                b.box(p + up * 4.64, .75, .2, .75, marine);
            }
        }
    b.box({0, deckHeight + .05, 0}, 18.6, .09, .29, marine);
}

void towerRoof(Builder& b, Vec3 base, double span, double height) {
    auto tip = base + up * height;
    b.taper(base, tip, span, span, .3, .3, blueRoof);
    for (int i = 0; i < 4; i++) {
        auto n = ring(i * pi / 2), t = cross(up, n);
        bar(b, base + (n + t) * (.5 * span), tip, .3, lead);
        for (double k : {-.5, 0., .5})
            bar(b, base + (n + t * k) * (.502 * span), tip + n * .13, .13, lead);
    }
    b.tube(tip - up * .2, tip + up * 1.42, .19, gold, 8, true);
    spindle(b, tip + up * .74, .77, .39, 0, gold, 8);
}

void stonePier(Builder& b, double z) {
    // The straight quay walls meet semicircular cutwaters. Every course wraps
    // the ends at the same radius as the corresponding ledge along the side.
    auto course = [&](double y, double height, double r, Paint paint) {
        Vec3 center{0, y + height * .5, z};
        b.box(center, 35., height, 2 * r, paint);
        for (double x : {-17.5, 17.5}) {
            auto p = Vec3{x, y, z};
            b.tube(p, p + up * height, r, paint, 20, true);
        }
    };
    course(-5., 5.47, 11.21, cutwater);
    course(.47, 1.2, 11.08, bridgeStone);
    course(1.67, 2.13, 10.81, granite);
    course(3.8, 8.62, 10.46, bridgeStone);
    course(12.42, .69, 10.71, bridgeTrim);
    for (int i = 0; i < 9; ++i) {
        auto y = 4.82 + i * .86;
        for (double x : {-17.5, 17.5})
            b.tube({x, y, z}, {x, y + .09, z}, 10.51, cutwater, 20);
    }
    for (double sign : {-1., 1.}) {
        b.box({sign * 18., 13.56, z}, 11.8, 1.54, 19.85, granite);
        auto center = Vec3{sign * 17.5, 0, z};
        for (int j = -7; j <= 7; ++j) {
            Vec3 n = ring(j * pi / 14) * sign;
            auto r = center + n * 10.6 + up * 13.08;
            bar(b, r, r + up * 1.1, .19, chain);
            if (j < 7)
                bar(b, r + up * 1.1, center + ring((j + 1) * pi / 14) * (sign * 10.6) + up * 14.18, .2,
                    marine);
        }
        Vec3 house = center + up * 16.13 + south * std::copysign(4., -z);
        b.box(house, 5.7, 4.04, 5., ashlar);
        b.taper(house + up * 2., house + up * 4.2, 6.4, 5.6, 3.35, .75, blueRoof);
        for (int k = 0; k < 4; ++k) {
            auto n = ring(k * pi / 2);
            rectangle(b, house + n * (k % 2 ? 2.54 : 2.89), n, 4., 1.75, midnight);
        }
    }
}
void towerGateway(Builder& b, double z, bool main) {
    double depth = main ? 10.4 : 7.25, half = main ? 10. : 11.45;
    double shoulder = main ? 23.7 : 18.15, top = main ? 50.4 : 25.75, cap = main ? 30.85 : 23.1;
    Vec3 base = south * z;
    for (double s : {-1., 1.}) {
        double w = half - 5.39;
        auto p = base + east * (s * (half - .5 * w));
        b.box(p + up * ((cap + 9.) * .5), w, cap - 9., depth, bridgeStone);
        for (double y : {14.4, shoulder})
            b.box(p + up * y, w + .36, .56, depth + .45, bridgeTrim);
        for (double sign : {-1., 1.}) {
            auto n = south * sign;
            auto edge = p + n * (depth * .5);
            lancet(b, edge + up * 15.26, n, 1.34, main ? 5.85 : 4.9);
            bar(b, edge - east * (s * (w * .5 - .15)) + up * 13.,
                edge - east * (s * (w * .5 - .15)) + up * shoulder, .52, bridgeTrim);
        }
    }
    vault(b, base + up * shoulder, south, 5.39, cap - shoulder - .76, cap - shoulder, depth, true, .66,
          bridgeStone);
    b.box(base + up * ((top + cap) * .5), 2 * half, top - cap, depth, bridgeStone);
    b.box(base + up * (top - .54), 2 * half + .95, 1.09, depth + .88, bridgeTrim);
    b.box(base + up * cap, 2 * half + .62, .55, depth + .4, granite);
    for (double sign : {-1., 1.}) {
        auto n = south * sign;
        auto e = base + n * (depth * .5);
        if (main) {
            for (double x : {-8., -5., -1.73, 1.73, 5., 8.}) {
                lancet(b, e + east * x + up * 32.1, n, 1.76, 7.);
                lancet(b, e + east * x + up * 41.95, n, 1.58, 5.5, midnight);
            }
            b.box(e + up * 40.75, 20.6, .6, .76, bridgeTrim);
            for (double h : {17.46, 21.52, 26.15, 28.73}) {
                for (double x : {-8.15, 8.15})
                    b.box(e + east * x + up * h, 4.54, .22, .24, pierEdge);
            }
            for (double h : {32.75, 36.47, 42.39, 46.66})
                b.box(e + up * h, 19.97, .21, .26, pierEdge);
            for (double x : {-9., -6.65, -3.34, 0., 3.34, 6.65, 9.})
                b.box(e + east * x + up * 39.84, .39, 18., .57, pierEdge);
            for (double x : {-3.3, 3.3}) {
                auto p = e + east * x;
                b.tube(p + up * 41.3, p + up * 51.91, .69, trim, 8, true);
                spindle(b, p + up * 51.9, 3.7, .81, 0, slate, 8);
            }
            // A shallow central gable connects the two steep slate roofs.
            auto a = e + up * 50.37 + n * .1;
            b.triangle(a - cross(up, n) * 3.42, a + cross(up, n) * 3.42, a + up * 6., bridgeStone);
            for (double s : {-1., 1.})
                bar(b, a + east * (s * 3.5), a + up * 6.21, .41, bridgeTrim);
            lancet(b, a + up * .24, n, 2., 3.4);
        } else {
            for (int i = -4; i <= 4; i++)
                lancet(b, e + east * (i * 2.15) + up * 23.35, n, 1.06, 1.65);
        }
        // Narrow faces overlook the river between the octagonal turrets.
        if (main) {
            auto river = base + east * (half * sign);
            for (double y : {15.7, 23.9, 32.4, 41.75}) {
                for (int j = -1; j <= 1; j++) {
                    auto p = river + south * (j * 2.28) + up * (y + 1.03);
                    double h = j == 0 ? 4.12 : 3.59;
                    rectangle(b, p + up * 1.89 + east * (sign * .07), east * sign, 1.87, h + .13, bridgeTrim);
                    lancet(b, p + east * (sign * .13), east * sign, 1.21, h - .29, shadow);
                    b.box(p + up * 1.91, .61, .19, 1.93, bridgeTrim);
                }
                b.box(river + up * (y + 6.52), .85, .49, 9., bridgeTrim);
                b.box(river + up * (y + .78), .54, .33, 7.31, bridgeTrim);
                for (double z : {-3.41, 3.41})
                    b.box(river + up * (y + 2.34) + south * z, .33, 7.96, .27, pierEdge);
            }
        }
    }
    for (double x : {-1., 1.}) {
        for (double s : {-1., 1.}) {
            auto foot = base + east * (x * half) + south * (s * depth * .5);
            double high = main ? 56.1 : 27.2;
            b.tube(foot + up * 11.6, foot + up * high, 1.22, granite, 8, true);
            b.tube(foot + up * (high - 13.), foot + up * high, 1.48, ashlar, 8);
            for (double y : {high - 13., high - 6.28, high - 1.65, high - .68})
                b.tube(foot + up * y, foot + up * (y + .44), 1.59, trim, 8, true);
            for (int j = 0; j < 4; j++) {
                auto n = ring(j * pi / 2);
                lancet(b, foot + n * 1.48 + up * (high - 5.65), n, .59, 2.84);
            }
            spindle(b, foot + up * high, main ? 5.9 : 3.9, 1.69, 0, blueRoof, 8);
            b.tube(foot + up * (high + (main ? 5.4 : 3.5)), foot + up * (high + (main ? 6.9 : 4.51)), .158,
                   gold, 6, true);
        }
        for (int i = -4; i <= 4; i++)
            b.box(base + Vec3{2. * i, top + .52, x * depth * .5}, 1.23, 1.32, .8, bridgeTrim);
        if (main) {
            auto p = base + east * (x * 5.39) + up * top;
            towerRoof(b, p, 9.85, 15.42);
            // Projecting gabled dormer between each pair of turrets.
            auto n = east * x, t = cross(up, n), gable = base + up * top + n * 10.18;
            b.box(gable - n * 1.82 + up * 2.91, 4.12, 5.84, 5.58, bridgeStone);
            auto a = gable + n * .27 + up * 5.78, c = a + up * 3.41;
            b.triangle(a - t * 2.79, a + t * 2.79, c, bridgeTrim);
            for (double sign : {-1., 1.}) {
                auto e = a + t * (sign * 2.84);
                b.beam(e, c, .49, .31, bridgeTrim);
                b.beam((e + c) * .5, (e + c) * .5 - n * 3.98, 2.46, 1.78, blueRoof);
            }
            for (int j = -1; j <= 1; ++j)
                lancet(b, gable + n * .28 + t * (j * 1.39) + up * 1.85, n, 1.17, 4.16);
            b.tube(c, c + up * 1.47, .14, gold, 6, true);
            auto pole = p + up * 15.43;
            b.tube(pole, pole + up * 9.8, .115, zinc, 6, true);
            spindle(b, pole + up * 9.31, 1.35, .35, 0, gold, 8);
            for (int j = -2; j <= 2; ++j) {
                auto p = pole + south * (j * .43);
                spindle(b, p + up * .31, 3. - std::abs(j) * .71, .54, .16, gold, 6);
            }
        }
    }
    if (main)
        b.taper(base + up * top, base + up * (top + 5.78), 6.81, depth, 1.4, depth, blueRoof);
    else
        b.taper(base + up * top, base + up * (top + 4.18), 21.2, depth, 17.4, .77, blueRoof);
}

void walkway(Builder& b, double x) {
    constexpr double floor = deckHeight + 33.5, span = 73.2;
    b.box({x, floor, 0}, 4.28, .78, span, powder);
    b.box({x, floor + 1.85, 0}, 3.41, 3.3, span, midnight);
    b.box({x, floor + 3.83, 0}, 4.14, .66, span, chain);
    b.box({x, floor + 4.26, 0}, 4.26, .21, span, chalk);
    for (double side : {-1., 1.}) {
        Vec3 edge{x + side * 1.91, floor, -.5 * span};
        for (double y : {-.65, .41, 3.31, 4.26}) {
            auto a = edge + up * y;
            b.beam(a, a + south * span, .56, .52, y < 0 ? marine : chain);
        }
        for (int j = 0; j < 19; ++j) {
            auto a = edge + south * (j * span / 19.), c = edge + south * ((j + 1) * span / 19.);
            bar(b, a, c + up * 3.83, .42, chalk);
            bar(b, c, a + up * 3.83, .42, chalk);
            b.beam(a - up * .65, a + up * 4.35, .2, .19, chalk);
            if (j == 9) {
                auto p = (a + c) * .5 + up * 1.86 + east * (side * .37);
                b.tube(p, p + east * (side * .23), 1.43, chalk, 18, true);
                b.tube(p + east * (side * .23), p + east * (side * .31), 1.02, crimson, 12, true);
            }
        }
    }
}

void suspension(Builder& b, double x, double s) {
    // A stiffened chain has two curved chords with deeper webs at midspan.
    // The hangers terminate on the same profile as the deck.
    auto curve = [&](double t, double chord) {
        double z = s * (45.5 + (gateZ - 45.5) * t);
        double sag = 4. * t * (1. - t);
        return Vec3{x, 46.45 - 20.66 * t - 17.89 * sag + chord * (.7 + 3.45 * sag), z};
    };
    constexpr int n = 30;
    for (int i = 0; i < n; i++) {
        double t = i / double(n), u = (i + 1.) / n;
        auto a = curve(t, 0), c = curve(u, 0), d = curve(t, 1), e = curve(u, 1);
        b.beam(a, c, 1.09, .86, chain);
        b.beam(d, e, 1.04, .86, chain);
        auto trim = east * std::copysign(.56, x);
        bar(b, d + trim, e + trim, .24, chalk);
        bar(b, a + trim, c + trim, .25, powder);
        if (i % 2)
            bar(b, a, e, .41, chalk);
        else
            bar(b, d, c, .41, chalk);
        if (i % 2 == 1) {
            Vec3 p{x, bridgeElevation(a.z) - 1., a.z};
            b.beam(p, a, .23, .29, whiteSteel);
            b.box(a, .98, 1.43, .93, marine);
            b.box(p + up * 1.6, .74, 1.84, .82, chain);
        }
    }
    for (double d : {0., 1.}) {
        Vec3 p{x, bridgeElevation(163.), s * 163.};
        b.beam(curve(1., d), p + up * (1.28 * d), 1., .91, chain);
    }
}

void towerBridge(Builder& b) {
    deck(b);
    for (double s : {-1., 1.}) {
        stonePier(b, pierZ * s);
        towerGateway(b, pierZ * s, true);
        b.box({0, 1.5, gateZ * s}, 26.5, 18.4, 9., granite);
        b.box({0, 10.56, gateZ * s}, 27., .96, 9.8, trim);
        towerGateway(b, gateZ * s, false);
        for (double x : {-1., 1.}) {
            suspension(b, 9.27 * x, s);
            b.box({x * 10.73, 7.24, s * 162.}, 3.6, 9.7, 6.1, ashlar);
            b.box({x * 10.73, 12.22, s * 162.}, 4., .69, 6.65, trim);
        }
        // Masonry approaches flanking the river, bridged over the riverside path.
        auto p = south * (s * 151.37);
        b.box(p + up * 9.02, 18.7, 1.16, 17.25, granite);
        for (double z : {-4.18, 4.18})
            vault(b, p + south * z + up * 4.97, east, 3., 3., 3.47, 18.46, false, .59, granite);
        for (double z : {-8.36, 0., 8.36}) {
            b.box(p + south * z + up * 2., 18.46, 12.88, 2.36, granite);
            b.box(p + south * z + up * 4.92, 19.29, .5, 2.56, trim);
        }
        b.box(p + up * 9.72, 19.24, .28, 18.6, trim);
        walkway(b, s * 7.34);
        // Projectors above the water, mounted on the cutwaters.
        for (double x : {-24.9, 24.9}) {
            for (double d : {-6.2, 6.2}) {
                Vec3 base{x, 13.31, s * pierZ + d};
                b.box(base, .95, .40, .84, slate);
                b.box(base + up * .31, .72, .29, .63, {0xf2f7ff, lamp});
            }
        }
    }
    for (auto& v : b.meshes.back().vertices) {
        if (v.material != matte && v.material != steel)
            continue;
        // Unrotated site coordinates locate the stone towers, approaches
        // and illuminated high-level truss without a world-space lookup.
        Vec3 point{v.x, v.y, v.z};
        v.u = float(dot(point,b.xAxis));
        v.v = float(dot(point,b.zAxis));
        v.material |= towerBridgeLight;
    }
}

// London Eye. Capsules stay level as their supports step around the rim.
Vec3 wheel(double a) {
    return up * std::cos(a) + south * std::sin(a);
}
void pod(Builder& b, Vec3 p, Paint frame) {
    struct Section {
        double x, r;
    };
    constexpr Section shell[]{{-4.08, .3},  {-3.88, 1.05}, {-3.2, 1.73}, {-2.28, 2.02}, {0, 2.12},
                              {2.28, 2.02}, {3.2, 1.73},   {3.88, 1.05}, {4.08, .3}};
    constexpr int n = 12;
    for (int i = 0; i < n; i++) {
        auto v = wheel(i * 2 * pi / n), w = wheel((i + 1) * 2 * pi / n);
        for (size_t j = 1; j < std::size(shell); ++j) {
            auto point = [&](int k, Vec3 n) { return p + east * shell[k].x + n * shell[k].r; };
            auto a = point(j - 1, v), c = point(j, v);
            // The end glazing wraps to a small end boss. Keep the one
            // crimson cabin's painted collars visible from the river.
            constexpr Paint curved{0x41565f, steel}, lower{0x303b40, steel};
            bool end = j == 1 || j + 1 == std::size(shell);
            bool red = frame.rgb == crimson.rgb;
            auto pane = i == 5 || i == 6   ? frame
                        : end              ? (red ? crimson : curved)
                        : i == 4 || i == 7 ? lower
                                           : skyGlass;
            b.quad(a, point(j - 1, w), point(j, w), c, pane);
            if (i == 2 || i == 10)
                bar(b, a, c, .087, zinc);
        }
        for (double s : {-1., 1.}) {
            auto center = p + east * (2.28 * s);
            bar(b, center + v * 2.08, center + w * 2.08, .29, frame);
        }
    }
    b.tube(p - east * 4.13, p + east * 4.13, .31, frame.rgb == crimson.rgb ? frame : iron, 8, true);
    for (double s : {-1., 1.}) {
        auto edge = p + east * (3.93 * s);
        bar(b, edge - south * 1.32 - up * .88, edge + south * 1.32 - up * .88, .093, iron);
    }
    b.box(p - up * 1.28, 5.42, .27, 3.26, iron);
    for (double s : {-1., 1.}) {
        auto edge = p + south * (s * 1.73) - up * 1.05;
        bar(b, edge - east * 2.04, edge + east * 2.04, .13, iron);
    }
}

void londonEye(Builder& b) {
    constexpr Paint enamel{0xe8e6df, steel}, glow{0xff62c3, lamp};
    auto center = up * observation::hub;
    b.tube(center - east * 5.37, center + east * 18.89, 1.37, whiteSteel, 20, true);
    b.tube(center - east * 5.44, center + east * 6.08, 2.52, enamel, 24, true);
    b.tube(center - east * 5.57, center - east * 5.29, 2.12, slate, 20, true);
    b.tube(center - east * 5.82, center - east * 5.5, 1.32, iron, 18, true);
    b.tube(center + east * 6., center + east * 13.84, 2.07, zinc, 18, true);
    for (double sign : {-1., 1.}) {
        auto hub = center + east * (4.48 * sign);
        b.tube(hub - east * .8, hub + east * .8, 3.11, enamel, 20, true);
        auto base = Vec3{36.65, 4., 13. * sign};
        auto axle = center + east * 10.41 + south * (sign * 1.18);
        b.tube(base, axle, 1.64, enamel, 16, true);
        b.tube(base, mix(base, axle, .22), 2.02, zinc, 16, true);
        b.box(base - up * 3.38, 8.5, 9.4, 6.24, pier);
        b.box(base + up * 1.21, 8.94, 1.3, 6.61, trim);
        for (int j = 0; j < 4; j++) {
            auto a = Vec3{64., 5.9, sign * (5.2 + 1.42 * j)};
            b.tube(a, center + east * (13.15 + j * 1.16), .111, whiteSteel, 5);
            b.box(a - up * 2.33, 3.5, 5.2, 1.32, iron);
        }
    }
    for (auto& v : b.meshes.back().vertices)
        if (v.material == steel)
            v.material |= observation::rim | observation::fixed;
    // The rim is a triangular truss made from 64 chord sections. Each pair
    // carries one capsule externally, clear of the spoke attachment points.
    for (int j = 0; j < 64; j++) {
        auto& vertices = b.meshes.back().vertices;
        size_t start = vertices.size(), podStart = SIZE_MAX;
        double a = 2 * pi * j / 64, c = 2 * pi * (j + 1) / 64;
        auto u = wheel(a), v = wheel(c);
        auto tail = center + u * 57.15, head = center + v * 57.15;
        b.tube(tail, head, .41, enamel, 7);
        for (double s : {-1., 1.}) {
            auto end = east * (2.26 * s);
            auto p = center + u * 60. + end, q = center + v * 60. + end;
            b.tube(p, q, .37, enamel, 7);
            bar(b, p, tail, .36, whiteSteel);
            bar(b, p, head, .32, whiteSteel);
            bar(b, p, q - end * 2., .22, whiteSteel);
            if (j % 2 == 0)
                bar(b, p, center + u * 62.72 + end, .62, whiteSteel);
            // Narrow light tubes follow the outside chords. The lamps
            // share their supports' rotation in both view and reflection.
            auto lit = p + u * .19 + end * .163;
            bar(b, lit, q + v * .19 + end * .163, .105, glow);
            if (j % 2 == 0) {
                b.tube(lit, lit + end * .175, .23, glow, 6, true);
                b.meshes.back().lights.push_back({b.origin + b.rotate(lit + end * .175), false, true});
            }
        }
        auto shift = (j % 2 ? 1. : -1.);
        auto collar = center + east * (shift * 4.45);
        b.tube(collar + u * 2.45, tail, .069, zinc, 4);
        if (j % 4 == 1)
            b.tube(collar + wheel(a + pi * .39 * shift) * 2.32, head, .077, zinc, 4);
        if (j % 2 == 0) {
            bar(b, center + u * 60. - east * 2.31, center + u * 60. + east * 2.31, .42, zinc);
            podStart = vertices.size();
            pod(b, center + u * observation::orbit, j == 14 ? crimson : enamel);
        }
        for (size_t i = start; i < vertices.size(); ++i) {
            auto& v = vertices[i];
            bool capsule = i >= podStart;
            v.material |= observation::rim | (capsule ? observation::capsule : 0u);
            v.u = float(capsule ? u.z * observation::orbit : dot(b.zAxis, {v.x, v.y, v.z}));
            v.v = float(capsule ? u.y * observation::orbit : v.y - observation::hub);
        }
    }
    // The river edge has two distinct deck heights. Tubular piling carries
    // the open lattice loading stage, with a lower pontoon on the west side.
    b.box({6.1, 4.72, 0}, 24., .54, 45.13, zinc);
    b.box({8.92, 5.11, 0}, 6.34, .29, 45.7, whiteSteel);
    b.box({4.79, 1.36, 0}, 25.29, .72, 55.51, slate);
    b.box({-7.64, 1.79, 0}, .16, .22, 55.62, trim);
    for (double z : {-24., -14., -6., 6., 14., 24.}) {
        for (double x : {-5.49, 4.8, 12.})
            b.tube({x, -6, z}, {x, 4.66, z}, .62, iron, 8);
        b.box({8.22, 4.33, z}, 31., .41, 1.32, whiteSteel);
    }
    for (double y : {2.63, 5.31, 6.21})
        bar(b, {-5.82, y, -21.}, {-5.82, y, 21.}, .11, whiteSteel);
    for (int j = 0; j < 14; ++j) {
        auto a = Vec3{-5.82, 1.73, (j - 7) * 3.};
        bar(b, a, a + up * 4.56, .15, whiteSteel);
        auto cap = a + up * 2.76 + south * 1.5;
        for (double z : {0., 3.})
            bar(b, cap, a + south * z, .22, whiteSteel);
        auto post = Vec3{6.18, 5.24, a.z};
        bar(b, post, post + up * 3.47, .17, zinc);
    }
    b.box({10.57, 8.57, 0}, 10., .32, 41.8, whiteSteel);
    for (double sign : {-1., 1.}) {
        auto p = Vec3{1.62, 6.25, sign * 24.74};
        b.box(p - up * 1.76, 13.1, .79, 6.51, iron);
        for (double x : {-4., 4.})
            b.tube(p + east * x - up * 12., p + east * x - up, .81, iron, 8);
        b.box(p, 12.45, 3.1, 6., midnight);
        b.box(p + up * 1.66, 13., .62, 6.5, whiteSteel);
        for (int j = -2; j <= 2; ++j) {
            auto a = p - east * 6.26 + south * (j * 1.47);
            bar(b, a - up * 1.56, a + up * 1.54, .13, zinc);
        }
        // The fixed drive rails cradle the lower rim. Keep these beyond
        // the ends of the eight-metre gondolas at every angle.
        for (double x : {-5., 5.}) {
            auto rail = [&](double f) {
                auto d = wheel(pi - sign * (.26 + f * .214));
                return center + d * 60.6 + east * x;
            };
            for (int j = 0; j < 5; ++j) {
                auto a = rail(.2 * j), c = rail(.2 * (j + 1));
                b.beam(a, c, 1.22, .69, whiteSteel);
                b.tube(c - east * .71, c + east * .71, .49, {0xb78037, steel}, 6, true);
                if (j % 2 == 0)
                    bar(b, a, {x, 4.51, a.z}, .42, whiteSteel);
            }
            bar(b, rail(1.), {x, 4.66, sign * 20.}, .51, whiteSteel);
        }
    }
}

// Both hands rotate in the landmark vertex pass, including their shadows.
void clockDial(Builder& b, Vec3 center, Vec3 n) {
    constexpr Paint blue{0x123e69, steel}, ivory{0xfff5e4, lamp}, gilt{0xbd904d, steel};
    auto t = cross(up, n);
    auto disc = [&](double radius, double offset, Paint p) {
        b.tube(center + n * (offset - .13), center + n * offset, radius, p, 48, true);
    };
    disc(3.96, .1, gold);
    disc(3.68, .23, blue);
    disc(3.5, .36, ivory);
    auto face = center + n * .39;
    auto radial = [&](double a) { return t * std::sin(a) + up * std::cos(a); };
    auto ink = [&](Vec3 a, Vec3 c, double w, Paint p) {
        b.panel((a + c) * .5, unit(cross(c - a, n)) * (w * .5), (c - a) * .5, p);
    };
    for (int j = 0; j < 60; ++j) {
        auto u = radial(j * pi / 30), v = radial((j + 1) * pi / 30);
        ink(face + u * (j % 5 ? 3.15 : 3.08), face + u * 3.51, j % 5 ? .042 : .098, blue);
        for (double r : {1.82, 2.33, 3.09})
            ink(face + u * r, face + v * r, .059, blue);
        if (j % 5 == 0) {
            ink(face + u * .42, face + u * 2.32, .062, blue);
            // Fine radial leading between the hands and the opal panes.
            // Drop the decorative joints a little behind the blue rails.
            auto glass = center + n * .374;
            auto halfway = radial((j + 2.5) * pi / 30.), next = radial((j + 5.) * pi / 30.);
            for (double r : {.42, .84, 1.29}) {
                auto point = glass + halfway * (r + .25);
                ink(glass + u * r, point, .026, gilt);
                ink(point, glass + next * r, .026, gilt);
                ink(point, glass + halfway * (r + .48), .025, gilt);
            }
            ink(glass + halfway * 1.82, glass + halfway * 2.33, .048, blue);
        }
    }
    constexpr std::string_view numerals[]{"XII", "I",   "II",   "III", "IV", "V",
                                          "VI",  "VII", "VIII", "IX",  "X",  "XI"};
    for (int j = 0; j < 12; j++) {
        auto u = radial(j * pi / 6.), v = cross(u, n);
        auto glyphs = numerals[j];
        for (size_t i = 0; i < glyphs.size(); ++i) {
            auto p = face + u * 2.43 + v * ((double(i) - .5 * (glyphs.size() - 1)) * .32);
            auto q = p + u * .59;
            if (glyphs[i] == 'I')
                ink(p, q, .09, blue);
            else {
                auto d = v * .138, m = glyphs[i] == 'X' ? d : Vec3{};
                ink(p - m, q + d, .083, blue);
                ink(p + m, q - d, .083, blue);
            }
            ink(p - v * .125, p + v * .125, .044, blue);
            ink(q - v * .125, q + v * .125, .049, blue);
        }
    }
    clockHands(b, face, n, 3.50, blue.rgb);
    disc(.23, .58, gold);
}

// The paired galleries below and above the restored dials are darker
// and much finer-grained than the long blind tracery of the shaft.
void dialGallery(Builder& b, Vec3 n, double base, double height, Paint stone) {
    auto t = cross(up, n);
    for (int j = -4; j <= 4; ++j) {
        auto p = n * 6.27 + t * (j * 1.19) + up * base;
        rectangle(b, p + n * .06 + up * (height * .48), n, 1.07, height * .91, recess);
        constexpr Paint cavity{0x514237};
        rectangle(b, p + n * .09 + up * (height * .41), n, .85, height * .77, cavity);
        auto top = p + n * .128 + up * (height * .78);
        b.triangle(top - t * .43, top + t * .43, top + up * .49, cavity);
        for (double sign : {-1., 1.}) {
            auto a = top + t * (.43 * sign), d = top + up * .52;
            bar(b, a, d, .116, stone);
            auto q = p + n * .151 + t * (.31 * sign) + up * (height * .39);
            rectangle(b, q, n, .074, height * .71, stone);
        }
        rectangle(b, p + n * .253 + up * .38, n, 1.04, .32, stone);
        auto post = p + t * .595 + n * .24;
        b.tube(post, post + up * height, .176, stone, 6);
        b.tube(post + up * (height - .52), post + up * (height - .27), .27, gold, 6);
        b.box(post + up * .093, .43, .34, .67, stone);
    }
}

void elizabeth(Builder& b) {
    constexpr Paint honey{0xb49c7e, architecture::ashlar}, sand{0xc9b69a, architecture::ashlar},
        inlay{0x8e765c, architecture::ashlar}, roof{0x40494d, steel},
        freestone{0x9d876c, architecture::ashlar};
    b.box(up * 21.46, 12.08, 55.04, 12.08, honey);
    b.box(up * 55.21, 12.51, 17.61, 12.51, sand);
    for (double y : {3., 12.32, 20.86, 29.4, 37.94, 46.48, 50.16, 60.44, 64.02}) {
        double w = y >= 46 ? 13.73 : 12.78;
        b.box(up * y, w, y < 46 ? .35 : .58, w, sand);
        b.box(up * (y - .34), w - .21, .22, w - .21, inlay);
    }
    for (int i = 0; i < 4; i++) {
        auto n = ring(i * pi / 2), t = cross(up, n), edge = n * 6.04;
        for (int j = -3; j <= 3; j++) {
            auto p = edge + t * (j * 1.51);
            b.box(p + up * 24.85, .34, 43.1, .43, sand);
            b.box(p + n * .21 + up * 24.8, .115, 43.06, .115, freestone);
            if (j == 3)
                continue;
            for (int k = 0; k < 5; k++) {
                auto a = p + t * .755 + up * (4.78 + k * 8.54);
                lancet(b, a, n, .98, 6.63, freestone);
                for (double s : {-1., 1.}) {
                    auto slit = a + t * (.219 * s) + n * .07;
                    rectangle(b, slit + up * 3.04, n, .194, 5.84,
                              (k > 0 && (i % 2 && j >= -2 && j <= 1)) ? midnight : inlay);
                    rectangle(b, slit - up * .78, n, .24, 1.04, sand);
                    rectangle(b, slit - up * .79 + n * .041, n, .11, .78, inlay);
                }
                rectangle(b, a + n * .13 + up * 3.12, n, 1.1, .14, sand);
                rectangle(b, a + n * .136 + up * 5.62, n, 1.1, .11, sand);
            }
        }
        auto p = (n + t) * 5.89;
        b.box(p + up * 26., 1.18, 46., 1.18, sand);
        b.box(p + up * 55., 1.29, 17.81, 1.29, sand);
        for (double x : {-5.71, 5.71}) {
            auto q = edge + t * x;
            for (double dx : {-.29, 0., .29}) {
                auto r = q + t * dx + n * .43;
                b.tube(r + up * 3., r + up * 64., .138, sand, 5);
            }
            for (double y : {3.2, 12.31, 20.85, 29.39, 37.93, 46.47, 50.13, 60.44})
                b.box(q + n * .32 + up * y, .99, .51, .99, sand);
        }
        dialGallery(b, n, 46.74, 3.14, sand);
        dialGallery(b, n, 60.66, 3.07, sand);
        auto face = n * 6.32 + up * 55.;
        rectangle(b, face, n, 9.29, 8.72, freestone);
        for (int j = -2; j <= 2; ++j) {
            auto badge = face + n * .259 + up * 4.84 + t * (j * 1.65);
            rectangle(b, badge, n, 1.27, .62, whiteSteel);
            rectangle(b, badge + n * .014, n, .127, .62, crimson);
            rectangle(b, badge + n * .023, n, 1.26, .127, crimson);
        }
        clockDial(b, face + n * .04, n);
        for (double sign : {-1., 1.}) {
            auto q = face + t * (sign * 4.53);
            b.box(q + n * .15, .38, 9.43, .38, gold);
            for (double h : {-3.62, 3.62}) {
                auto a = face + n * .12 + up * h + t * (sign * 3.65);
                b.tube(a, a + n * .24, .54, gold, 8, true);
                b.tube(a + n * .22, a + n * .28, .31, honey, 8, true);
                b.tube(a + n * .27, a + n * .35, .14, gold, 6, true);
                for (int j = 0; j < 8; ++j) {
                    double angle = j * pi * .25;
                    auto r = t * std::cos(angle) + up * std::sin(angle);
                    auto axis = a + n * .36 + r * .37;
                    b.panel(axis, cross(r, n) * .086, r * .21, j % 2 ? gold : inlay);
                }
                for (double s : {-1., 1.})
                    b.tube(a + t * (.57 * s), a + t * (.57 * s) + n * .27, .17, gold, 6, true);
            }
        }
        for (double h : {-4.38, 4.38}) {
            auto a = face + up * h;
            b.beam(a - t * 4.62, a + t * 4.62, .31, .23, gold);
        }
        for (int j = -5; j <= 5; ++j) {
            auto a = n * 6.53 + t * (j * 1.04) + up * 64.21;
            b.box(a, .48, 1.22, .48, sand);
            spindle(b, a + up * .58, 1.11, .28, 0, gold, 6);
        }
        auto fin = (n + t) * 6.29;
        b.box(fin + up * 63.15, .83, 5.61, .83, sand);
        spindle(b, fin + up * 65.83, 3.78, .49, 0, gold, 6);
    }
    b.taper(up * 64.03, up * 69., 13.68, 13.68, 8.38, 8.38, roof);
    b.box(up * 72.45, 8.47, 7.11, 8.47, honey);
    b.taper(up * 75.88, up * 92.55, 9.19, 9.19, 1.08, 1.08, roof);
    for (int i = 0; i < 4; i++) {
        auto n = ring(i * pi / 2), t = cross(up, n);
        for (int j = -3; j <= 3; j++) {
            auto v = n + t * (j / 3.);
            bar(b, v * 6.92 + up * 64.03, v * 4.26 + up * 69., .17, j % 3 ? lead : gold);
            bar(b, v * 4.64 + up * 75.88, v * .56 + up * 92.55, .135, j % 3 ? lead : gold);
            for (double f : {.12, .27, .46, .58}) {
                if (std::abs(j) > 2 || j % 2 == 0)
                    continue;
                auto a = v * (4.67 - 4.08 * f) + up * (75.88 + 16.67 * f);
                b.tube(a - n * .09, a + n * .09, .23, gold, 6, true);
            }
        }
        for (int j = -2; j <= 2; j++)
            lancet(b, n * 4.26 + t * (1.5 * j) + up * 69.64, n, 1.07, 5.64);
        auto p = (n + t) * 4.17;
        b.box(p + up * 72.61, .81, 8.62, .81, sand);
        spindle(b, p + up * 76.75, 3.55, .58, 0, gold, 6);
        rectangle(b, n * 1.5 + up * 89.21, n, 1.2, 1.34, warm);
    }
    for (double y : {68.8, 75.96, 82.02, 89.81}) {
        double w = y <= 76 ? 9.46 : (y < 85 ? 6.73 : 2.94);
        b.box(up * y, w, .55, w, gold);
    }
    b.tube(up * 92., up * 96.03, .23, gold, 8, true);
    spindle(b, up * 92.3, 1.8, .78, .21, gold, 8);
    spindle(b, up * 95.62, .72, .31, 0, gold, 6);
    floodlitStone(b, palaceLight);
}

void gherkin(Builder& b) {
    constexpr Paint teal{0x234752, glass}, mist{0x67929d, glass}, deep{0x122637, glass};
    // Half a glazing bay of rotation per storey. Six dark bands mark the
    // spiral atria, crossing the opposite diagonals at each new floor.
    constexpr int bays = 36;
    auto point = [](int floor, int j) {
        double u = (floor - 17.) / (floor < 17 ? 17. : 22.);
        double radius = 28.25 - (floor < 17 ? 3.6 * u * u : 15. * std::pow(u, 2.42));
        return ring((j + floor * .5) * 2 * pi / bays, radius) + up * (4.27 * floor);
    };
    b.tube(up * (-6.), up * 10.1, 21.3, midnight, 36, true);
    for (int i = 0; i < 39; i++)
        for (int j = 0; j < bays; j++) {
            auto a = point(i, j), c = point(i, j + 1), d = point(i + 1, j), e = point(i + 1, j + 1);
            bool atrium = j % 6 < 2;
            if (i >= 2) {
                b.triangle(a, c, d, atrium ? deep : (j % 2 ? mist : teal));
                b.triangle(c, e, d, atrium ? deep : mist);
                bar(b, a, c, .145, iron);
            }
            bar(b, a, d, i < 2 ? .67 : .26, j % 6 == 1 ? lead : zinc);
            bar(b, c, d, i < 2 ? .67 : .26, whiteSteel);
        }
    double y = 39 * 4.27;
    for (int j = 0; j < bays; j++) {
        auto a = point(39, j), c = point(39, j + 1);
        bar(b, a, c, .37, zinc);
        for (int i = 1; i <= 7; ++i) {
            auto section = [&](int k) {
                double angle = pi * i / 16.;
                return unit(point(39, k) - up * y) *
                           (13.25 * std::cos(angle) * (1. - .25 * std::sin(angle))) +
                       up * (y + (180. - y) * std::sin(angle));
            };
            auto d = section(j), e = section(j + 1);
            b.quad(a, c, e, d, teal);
            if (j % 2 == 0)
                bar(b, a, d, .14, zinc);
            a = d;
            c = e;
        }
        b.triangle(a, c, up * 180., mist);
    }
}

void shard(Builder& b) {
    constexpr Paint mirror{0x809fad, glass}, silver{0xc0c9cc, steel}, reveal{0x344a56, steel},
        glazing{0x537889, office}, lit{0xffcd83, litOffice};
    // Eight unequal facets around London Bridge station. The upper ends
    // continue past their common floor plate as individual glass fins.
    constexpr Vec3 corners[]{{-27, 0, 5}, {-19, 0, -25}, {3, 0, -28}, {25, 0, -22},
                             {35, 0, 11}, {26, 0, 32},   {2, 0, 32},  {-21, 0, 30}};
    constexpr Vec3 center{2.75, 0, 1.35};
    constexpr double crown[]{309.35, 252., 293., 306., 254., 284., 245., 260.};
    constexpr double deck = 244.;
    for (int i = 0; i < 8; i++) {
        auto a = corners[i], c = corners[(i + 1) % 8];
        auto tangent = unit(c - a), normal = cross(up, tangent);
        auto point = [&](double y, double f) {
            double scale = 1. - y / 351.;
            return center + (mix(a, c, f) - center) * scale + up * y;
        };
        double extension = i % 2 ? 1.32 : 2.5;
        auto facade = [&](double y, double f) {
            return point(y, f) + normal * (i % 2 ? .24 : .82) + tangent * ((2 * f - 1.) * extension);
        };
        b.quad(point(-6., 1), point(-6., 0), point(deck, 0), point(deck, 1), reveal);
        b.triangle(center + up * deck, point(deck, 1), point(deck, 0), silver);
        for (int floor = 0; floor < 72; floor++) {
            auto y = deck * floor / 72, h = deck * (floor + 1) / 72;
            int n = std::max(3, int(length(facade(y, 1) - facade(y, 0)) / 1.72));
            for (int j = 0; j < n; ++j) {
                double u = double(j) / n, v = (j + 1.) / n;
                uint32_t room = uint32_t((i * 72 + floor) * 64 + j / 2);
                room = (room ^ (room >> 11)) * 0x9e3779b1u;
                room = (room ^ (room >> 16)) * 0x85ebca6bu;
                room ^= room >> 15;
                Paint pane = room % 19 < 3 ? lit : (i % 3 == 0 ? glazing : mirror);
                if (floor < 3 || floor == 32 || floor == 33 || floor == 52 || floor == 70)
                    pane = midnight;
                b.quad(facade(y, v), facade(y, u), facade(h, u), facade(h, v), pane);
            }
            bool band = floor % 9 == 0 || floor >= 68 || floor == 32;
            b.beam(facade(h, 0.), facade(h, 1.), .28, band ? .45 : .164, band ? silver : lead);
        }
        // Full-height mullions accentuate the convergence to a fine tip.
        for (int j = 1; j < 11; j++)
            bar(b, facade(0., j / 11.), facade(deck, j / 11.), .136, silver);
        for (double f : {0., 1.}) {
            auto p = facade(0., f);
            b.beam(p, facade(deck, f), .56, .61, silver);
            b.beam(p, p + up * 12., .84, .6, whiteSteel);
        }
        auto height = [&](double t) {
            return deck + (crown[i] - deck) * (i % 2 ? .58 + .42 * t : 1. - .42 * t);
        };
        auto fin = [&](double u, double v) {
            return mix(facade(deck, u), mix(facade(height(0.), 0), facade(height(1.), 1), u), v);
        };
        int rafters = std::max(1, int((crown[i] - deck) / 3.15));
        for (int j = 0; j < rafters; j++) {
            auto p = fin(0., double(j) / rafters), q = fin(1., double(j) / rafters);
            auto u = fin(0., (j + 1.) / rafters), v = fin(1., (j + 1.) / rafters);
            b.quad(q, p, u, v, i % 2 ? skyGlass : mirror);
            b.quad(p, q, v, u, skyGlass);
            b.beam(u, v, .24, .24, silver);
            if (!(j % 3))
                bar(b, (p + q) * .5, center + up * ((p.y + q.y) * .5), .59, zinc);
        }
        for (int j = 0; j <= 4; ++j)
            bar(b, fin(.25 * j, 0.), fin(.25 * j, 1.), j % 4 ? .22 : .61, silver);
        if (i == 0)
            b.box(fin(0., 1.), .64, .5, .64, redLight);
    }
    b.box(center + up * 253., 8., 18., 8., reveal);
    b.tube(center + up * 262., center + up * 295., 1.14, iron, 8, true);
    for (int i = 0; i < 4; i++) {
        auto n = ring(i * pi / 2.), t = cross(up, n);
        for (int j = 0; j < 7; ++j) {
            double y = 261. + 5. * j, r = 4. - j * .34;
            auto a = center + (n - t) * r + up * y, c = center + (n + t) * r + up * y;
            auto d = center + (n - t) * (r - .34) + up * (y + 5.);
            bar(b, a, c, .37, silver);
            bar(b, a, d, .42, silver);
            bar(b, c, d, .33, whiteSteel);
        }
    }
}

// Repeated orders, lunettes and bell lanterns at St Paul's.
constexpr Paint portland{0xd4cbb9}, marble{0xf1e8cf}, patina{0x64767a, steel};
void column(Builder& b, Vec3 base, double height, double r) {
    b.tube(base, base + up * height, r, portland, 9);
    for (double y : {0., height - 1.67 * r}) {
        auto p = base + up * y;
        b.tube(p, p + up * (1.67 * r), 1.28 * r, marble, 8, true);
    }
}

void roundWindow(Builder& b, Vec3 sill, Vec3 n, double r, double rise, Paint panel = shadow) {
    auto t = cross(up, n);
    auto p = sill + n * .05 + up * rise;
    rectangle(b, p - up * (.5 * rise), n, 2. * r, rise, panel);
    for (int j = 0; j < 8; ++j) {
        auto arc = [&](int k) { return p + (t * std::cos(pi * k / 8) + up * std::sin(pi * k / 8)) * r; };
        auto a = arc(j), c = arc(j + 1);
        b.triangle(p, a, c, panel);
        bar(b, a, c, r * .21, marble);
    }
    for (double sign : {-1., 1.}) {
        auto q = p + t * (r * sign);
        bar(b, q, q - up * rise, r * .17, trim);
    }
    bar(b, p + n * .05 - up * rise, p + n * .05 + up * r, r * .115, marble);
    bar(b, p - t * r, p + t * r, r * .17, marble);
}

void lantern(Builder& b, Vec3 base, double r, double height, bool central) {
    auto floor = base + up * (height * .085), cap = base + up * (height * .68);
    b.tube(base, floor, r, portland, 12, true);
    b.tube(floor, cap, r * .58, shadow, 12, true);
    b.tube(cap, cap + up * (height * .08), r * .98, marble, 12, true);
    for (int i = 0; i < 8; ++i)
        column(b, floor + ring(i * pi / 4, r * .76), cap.y - floor.y, .146 * r);
    auto stem = base + up * (height * .76);
    spindle(b, stem, height * .19, r * .85, r * .51, central ? slate : portland);
    spindle(b, stem + up * (height * .19), height * .05, r * .51, .28 * r, gold);
}

void stPaulDome(Builder& b) {
    b.tube(up * 28., up * 40.75, 20.05, portland, 32, true);
    b.tube(up * 40., up * 41.27, 21.08, marble, 32, true);
    b.tube(up * 41., up * 53.68, 17.83, granite, 32, true);
    b.tube(up * 52.3, up * 54.88, 20.5, portland, 32, true);
    b.tube(up * 54.87, up * 55.54, 21.1, marble, 32, true);
    b.tube(up * 55., up * 65.7, 16.26, ashlar, 32, true);
    b.tube(up * 64.9, up * 66.44, 16.72, marble, 32, true);
    for (int i = 0; i < 32; i++) {
        double a = (i + .5) * pi / 16.;
        auto n = ring(a), t = cross(up, n);
        auto base = n * 19.74 + up * 41.24;
        if (i % 2 == 0)
            roundWindow(b, n * 20.1 + up * 33.11, n, 1.07, 3.41, recess);
        else
            b.beam(n * 20.04 - t * .76 + up * 35.82, n * 20.04 + t * .76 + up * 35.82, .54, 8.04, trim);
        column(b, base, 11.1, .67);
        if (i % 4 == 1) {
            auto p = ring(a + pi / 32, 19.38) + up * 46.75;
            auto u = ring(a + pi / 32 + pi / 2, 1.76);
            b.beam(p - u, p + u, 2.14, 11.3, trim);
        } else if (i % 2 == 0) {
            auto normal = ring(a + pi / 32);
            roundWindow(b, normal * 17.86 + up * 42.69, normal, 1.31, 5.97);
        }
        auto p = n * 20.76 + up * 55.47;
        for (int j = -1; j <= 1; j++) {
            auto q = p + t * (j * 1.17);
            bar(b, q, q + up * 1.48, .29, trim);
        }
        b.beam(p - t * 2.12 + up * 1.47, p + t * 2.12 + up * 1.47, .54, .4, marble);
        if (i % 2 == 0)
            roundWindow(b, n * 16.27 + up * 57.41, n, 1.27, 4.09, midnight);
        else
            b.beam(n * 16.29 - t * .86 + up * 60., n * 16.29 + t * .86 + up * 60., .78, 9.78, portland);
    }
    // The lead shell rises from the upper drum to the Golden Gallery.
    auto dome = [](int j) {
        double a = 1.328 * j / 11.;
        return Vec3{16.13 * std::cos(a), 66.37 + 18.97 * std::sin(a), 0};
    };
    for (int j = 0; j < 11; ++j) {
        auto a = dome(j), c = dome(j + 1);
        spindle(b, up * a.y, c.y - a.y, a.x, c.x, patina, 64);
        for (int k = 0; k < 24; k++) {
            auto n = ring(k * pi / 12.);
            bar(b, n * a.x + up * a.y, n * c.x + up * c.y, .24, lead);
        }
    }
    b.tube(up * 84.21, up * 85.44, 4.17, marble, 20, true);
    lantern(b, up * 85.41, 3.92, 15.93, true);
    b.tube(up * 101., up * 107.42, .64, slate, 12, true);
    spindle(b, up * 105.61, 1.08, .59, 1.19, gold);
    spindle(b, up * 106.69, 1.02, 1.19, .51, gold);
    b.box(up * 109.04, .43, 3.95, .43, gold);
    b.box(up * 109.73, 2.73, .39, .41, gold);
}

void westFront(Builder& b) {
    b.box({-68.6, 12.4, 0}, 17.7, 36.8, 48.4, portland);
    for (int j = 0; j < 7; j++)
        b.box({-82., .21 + j * .4, 0}, 16.1 - j * 1.13, .48, 35. - j * .39, ashlar);
    for (double y : {3., 15.48, 29.4})
        b.box({-81.3, y, 0}, 10.61, 1.36, 33.6, marble);
    for (double s : {-1., 1.}) {
        for (double z : {2.12, 4.03, 8.07, 9.98, 14.02, 15.93}) {
            auto p = Vec3{-85.5, 3.66, s * z};
            column(b, p, 11.45, .78);
            if (z < 10.)
                column(b, p + up * 12.41, 12.78, .72);
        }
        Vec3 p{-77.33, 0, 20.35 * s};
        b.box(p + up * 14.39, 11.09, 40.78, 10.7, portland);
        b.box(p + up * 35.74, 11.69, 1.13, 11.14, marble);
        b.box(p + up * 40.49, 9.97, 9.16, 9.97, ashlar);
        b.box(p + up * 45.39, 11.16, 1.31, 11.16, marble);
        for (int k = 0; k < 4; ++k) {
            auto n = ring(k * pi / 2);
            roundWindow(b, p + n * 5.01 + up * 37.16, n, 1.83, 4.4);
            auto corner = p + (n + cross(up, n)) * 4.32;
            column(b, corner + up * 35., 10.54, .68);
            spindle(b, corner + up * 45.52, 5.41, .79, 0, marble, 6);
            if (k == 2) {
                auto q = p + n * 5.68 + up * 40.6;
                b.tube(q, q + n * .17, 2.21, gold, 24, true);
                b.tube(q + n * .17, q + n * .28, 1.95, slate, 24, true);
                bar(b, q + n * .35, q + n * .35 + up * .98 + south * .64, .17, gold);
                bar(b, q + n * .35, q + n * .35 + up * .39 - south * 1.42, .14, gold);
            }
        }
        b.tube(p + up * 45.8, p + up * 51.1, 4.6, portland, 12, true);
        lantern(b, p + up * 51., 4.82, 13.2, false);
        spindle(b, p + up * 64.13, 3.76, .81, 0, gold, 8);
        for (double y : {3.21, 15.51, 29.45, 34.21})
            b.box(p + up * y, 11.89, 1.32, 11.55, marble);
        for (int k = 0; k < 4; k++) {
            auto n = ring(k * pi / 2), q = p + n * 5.64;
            for (double h : {5.4, 17.8, 26.6})
                roundWindow(b, q + up * h, n, 1.41, 5.01);
            for (double z : {-3.84, -2.57, 2.57, 3.84}) {
                auto a = q + cross(up, n) * z;
                b.box(a + up * 17.85, .93, 29.86, .93, portland);
                b.box(a + up * 31.92, 1.22, 1.25, 1.22, marble);
            }
        }
    }
    for (int j = -2; j <= 2; j++) {
        auto p = Vec3{-77.51, 3.7, j * 5.89};
        roundWindow(b, p, east * (-1.), 1.82, 7.23, shadow);
        roundWindow(b, p + up * 13.2, east * (-1.), 1.48, 6.15, midnight);
    }
    auto peak = Vec3{-86.66, 36.02, 0};
    auto a = Vec3{-86.66, 29.73, -11.}, c = Vec3{-86.66, 29.73, 11.};
    b.triangle(a, c, peak, ashlar);
    b.beam(a, peak, .91, .71, marble);
    b.beam(c, peak, .91, .71, marble);
    b.taper({-81.87, 29.77, 0}, {-81.87, 35.84, 0}, 9.45, 21.73, 9.45, .51, trim);
}

void stPauls(Builder& b) {
    b.box({-2.54, 12.54, 0}, 126.24, 37.08, 34.56, portland);
    b.box(up * 12.48, 33.14, 36.96, 70.2, portland);
    b.tube({61., -6., 0}, {61., 30.6, 0}, 8.92, portland, 16, true);
    for (double h : {3.2, 15.5, 29.61}) {
        b.box({-1.4, h, 0}, 125.66, 1.11, 35.65, trim);
        b.box(up * h, 34.4, 1.17, 71.56, trim);
        b.tube({61., h - .56, 0}, {61., h + .56, 0}, 9.55, trim, 16, true);
    }
    for (int i = -3; i <= 3; i++) {
        auto n = ring(pi * i / 7.);
        for (double h : {5.3, 18.6})
            roundWindow(b, n * 8.98 + east * 61. + up * h, n, 1.17, 5.68);
    }
    for (double s : {-1., 1.}) {
        auto p = south * (s * 35.65);
        b.tube(p - up * 6., p + up * 2.87, 8., ashlar, 18, true);
        b.tube(p + up * 14.55, p + up * 16.12, 7.44, marble, 18, true);
        b.tube(p + up * 15.77, p + up * 23.41, 6.86, portland, 18, true);
        for (int j = 0; j < 6; j++) {
            auto n = ring(j * pi / 5) * (-s);
            column(b, p + n * 6.63 + up * 2.88, 11.72, .62);
        }
        for (int j = -3; j <= 3; j++) {
            auto n = south * s;
            auto a = east * (j * 4.78) + n * 35.14;
            if (std::abs(j) > 1)
                roundWindow(b, a + up * 4.48, n, 1.32, 7.5);
            if (j % 2 == 0)
                roundWindow(b, a + up * 19.16, n, 1.18, 5.79);
            b.box(a + up * 28.61, .82, 3.88, .67, trim);
        }
        auto gable = p + up * 30.;
        auto u = cross(up, south * s) * 10.35;
        b.triangle(gable - u, gable + u, gable + up * 6.4, ashlar);
        for (double sign : {-1., 1.}) {
            auto n = east * sign;
            auto q = Vec3{sign * 16.61, 0, s * 26.5};
            for (int j = -1; j <= 1; ++j) {
                auto a = q + south * (j * 5.61);
                roundWindow(b, a + up * 4.51, n, 1.69, 6.67, midnight);
                roundWindow(b, a + up * 18.44, n, 1.48, 4.7, recess);
                b.box(a + south * (s * 2.45) + up * 16.65, .73, 27.2, .87, trim);
            }
            b.beam(gable + u * sign, gable + up * 6.4, .94, .78, marble);
            b.box({sign * 13.96, 30.7, s * 33.35}, 3.21, 2.36, 3.21, trim);
            spindle(b, {sign * 13.96, 31.78, s * 33.35}, 2.11, 1.44, .62, portland, 8);
        }
        for (int j = -5; j <= 5; j++) {
            double x = j * 10.45;
            if (std::abs(j) < 2)
                continue;
            auto n = south * s;
            auto p = east * x + n * 17.33;
            roundWindow(b, p + up * 4.46, n, 1.81, 6.52, midnight);
            roundWindow(b, p + up * 18.2, n, 1.48, 4.1, recess);
            for (double k : {-1., 1.}) {
                auto a = p + east * (k * 4.36);
                b.box(a + up * 16.27, .94, 26.61, .73, marble);
                b.box(a + up * 29.08, 1.27, 1.92, 1.23, trim);
            }
        }
    }
    b.taper({-2.5, 31., 0}, {-2.5, 35.21, 0}, 127., 17., 127., .37, patina);
    b.taper(up * 30.91, up * 35.42, 16.7, 71., .45, 71., patina);
    westFront(b);
    stPaulDome(b);
}

void arcRelief(Builder& b, Vec3 foot, Vec3 n) {
    // Three planes of limestone relief. Broad drapery and repeated ridges
    // retain shadow and silhouette as the smaller details recede.
    auto t = cross(up, n);
    rectangle(b, foot + up * 10.95 + n * .04, n, 9.25, 16.62, pier);
    b.box(foot + up * 2.65, 10.52, 1.79, 2.64, portland);
    b.box(foot + up * 3.47, 10.98, .59, 2.94, marble);
    for (int i = -3; i <= 3; i++) {
        double h = 10.1 - std::abs(i) * 1.53;
        auto p = foot + t * (i * 1.24) + n * (i % 2 ? .61 : 1.15) + up * 3.67;
        auto q = p + up * h + t * (i % 2 ? 1.06 : -.92);
        b.taper(p, q, 2.56, 1.72, .83, .81, portland);
        b.beam(q, q + t * .94 - up * 2.61, .8, 1.1, trim);
        spindle(b, q - up * .26, .87, .71, .27, marble, 8);
    }
    auto pivot = foot + up * 12.56 + n * 1.21;
    for (double s : {-1., 1.}) {
        for (int i = 0; i < 6; ++i) {
            auto end = pivot + t * (s * (4.36 - i * .49)) + up * (1.91 + i * .89);
            b.beam(pivot, end, .73, .95, i % 2 ? trim : marble);
        }
    }
    b.taper(pivot - up * 1.45, pivot + up * 4.88, 2.74, 1.3, 1.3, 1.1, portland);
    spindle(b, pivot + up * 4.72, 1.24, .87, .37, trim, 8);
    auto panel = foot + up * 26.58;
    b.box(panel, 11.72, 6.87, .71, trim);
    rectangle(b, panel + n * .38, n, 10.74, 5.76, pier);
    for (int i = -5; i <= 5; i++) {
        auto p = panel + n * .57 + t * (i * .89);
        auto u = p + up * (i % 3 == 0 ? 1.86 : 1.04);
        b.beam(p - up * 2.46, u + t * (i % 2 ? .3 : -.5), .66, .73, portland);
    }
}

void arcDeTriomphe(Builder& b) {
    constexpr double w = 22.41, d = 11.105, r = 7.31, q = 4.22;
    for (double s : {-1., 1.}) {
        auto n = east * s, center = n * ((w + r) * .5);
        for (double side : {-1., 1.}) {
            auto p = center + south * (side * .5 * (d + q));
            b.box(p + up * 6.85, w - r, 26.3, d - q, ashlar);
            for (double y : {1.38, 14.37})
                b.box(p + up * y, w - r + .36, 1.19, d - q + .29, trim);
            arcRelief(b, center + south * (side * d), south * side);
            for (double x : {r + .98, w - .98})
                b.box({s * x, 11.39, side * d}, .56, 20.56, .52, trim);
        }
        vault(b, center + up * 14.46, east, q, q, 5.54, w - r, false, .76);
        b.box(center + up * 25.36, w - r, 10.72, 2 * d, ashlar);
        b.box(center + up * 21.66, w - r + .54, 1.03, 2 * d + .79, trim);
        auto edge = n * (w + .14);
        b.beam(edge - south * 5.32 + up * 21.86, edge + south * 5.32 + up * 21.86, .8, .49, marble);
        b.box(edge + up * 26.73, .53, 6.02, 15.81, trim);
        for (int i = -6; i <= 6; i++) {
            auto p = edge + south * (i * 1.13) + up * 26.6;
            b.box(p + n * .42, .59, 3.92 - std::abs(i) * .25, .86, pier);
        }
    }
    vault(b, up * 22.11, south, r, r, 8.61, 2 * d, false, .81);
    for (int j = 0; j < 24; j++) {
        auto u = east * std::cos(j * pi / 24) + up * std::sin(j * pi / 24);
        auto v = east * std::cos((j + 1) * pi / 24) + up * std::sin((j + 1) * pi / 24);
        auto p = up * 22.11 + u * 7.19;
        bar(b, p - south * d, p + south * d, .17, trim);
        for (int k = -6; k <= 6; k++) {
            auto a = up * 22.11 + south * (k * 1.68);
            bar(b, a + u * 7.16, a + v * 7.16, .19, trim);
        }
    }
    b.box(up * 39.64, 2 * w, 17.84, 2 * d, ashlar);
    b.box(up * 48.7, 44.7, 1.32, 22., pier);
    for (double y : {31., 32.26, 37.38, 39.14, 46.87, 48.43}) {
        double extra = y == 39.14 ? 2.59 : 1.53;
        b.box(up * y, 2 * w + extra, .85, 2 * d + extra, trim);
    }
    for (int k = 0; k < 4; k++) {
        auto n = ring(k * pi / 2), t = cross(up, n);
        double a = k % 2 ? w : d;
        auto face = n * (k % 2 ? d : w);
        int count = k % 2 ? 9 : 5;
        b.beam(face - t * a + up * 49.36, face + t * a + up * 49.36, .31, .36, trim);
        for (int j = 0; j < count; ++j) {
            auto p = face + t * ((2. * j + 1 - count) * a / count);
            auto medallion = p + up * 43.3;
            rectangle(b, medallion + n * .04, n, 3.24, 4.26, recess);
            rectangle(b, medallion + n * .09, n, 2.95, 3.96, portland);
            b.tube(medallion, medallion + n * .43, 1.42, trim, 12, true);
            b.tube(medallion + n * .42, medallion + n * .57, 1.08, ashlar, 12, true);
            for (int i = -4; i <= 4; i++) {
                auto q = p + t * (i * .47) + n * .24;
                b.box(q + up * 34.9, .46, 3.03 - .19 * std::abs(i), .51, i % 2 ? trim : portland);
            }
            auto end = p + t * (a / count);
            b.box(end + up * 43.4, .71, 6.64, .73, trim);
        }
    }
    b.box(up * (-2.54), 47.2, 5.23, 24.4, pier);
    b.box(up * (-2.73), 48.8, 4.85, 26.1, ashlar);
    b.box(up * (-2.97), 50.6, 4.52, 27.8, pierEdge);
    b.box(up * .23, 10.9, .46, 7.79, pier);
    b.tube(up * .42, up * .74, 1.3, bronze, 20, true);
    spindle(b, up * .73, .63, .57, 0, warm, 8);
}

// The courtyard falls away towards the Seine in the elevation tiles. Give
// the paving the same gentle grade as the terrain so the smaller pyramids
// remain seated at all four corners.
Vec3 paving(Vec3 p) {
    return p + up * (.34 - .001 * dot(p, ring(pi / 4)) + .048 * dot(p, ring(3 * pi / 4)));
}

void glassPyramid(Builder& b, Vec3 center, double width, double height, int cells) {
    constexpr Paint clear{0x506771, glass}, pewter{0x3c5156, glass};
    for (int side = 0; side < 4; side++) {
        auto n = ring(pi * (side * .5 + .25)), t = cross(up, n);
        auto a = paving(center + (n - t) * (width * .5)), c = paving(center + (n + t) * (width * .5)),
             top = paving(center) + up * height;
        auto node = [&](int i, int j) { return top + ((a - top) * i + (c - top) * j) * (1. / cells); };
        for (int i = 0; i < cells; ++i) {
            auto p = node(i, 0), q = node(0, i);
            bar(b, p, node(i, cells - i), i ? .102 : .29, zinc);
            bar(b, q, node(cells - i, i), i ? .102 : .29, zinc);
            for (int j = 0; j < cells - i; j++) {
                auto material = (i + 3 * j + side) % 7 ? clear : pewter;
                if (i + j + 1 == cells)
                    b.triangle(node(i, j), node(i + 1, j), node(i, j + 1), material);
                else
                    b.quad(node(i, j), node(i + 1, j), node(i + 1, j + 1), node(i, j + 1), material);
            }
        }
        b.beam(a, c, .48, .51, zinc);
        b.quad(a - up * 5., c - up * 5., c, a, granite);
        if (cells > 8 && side == 2) {
            // Glazed entrance at the western face, beneath a shallow canopy.
            auto sill = (a + c) * .5 + n * .26;
            auto lintel = sill + up * 3.77 - n * 2.62;
            b.quad(sill - t * 4.23, sill + t * 4.23, lintel + t * 3.04, lintel - t * 3.04, midnight);
            b.beam(lintel - t * 3.64, lintel + t * 3.64, 2.04, .39, zinc);
            for (int i = -2; i <= 2; ++i)
                bar(b, sill + t * (i * 2.12), lintel + t * (i * 1.52), .29, lead);
        }
    }
}

void louvre(Builder& b) {
    // Turn the exclusion diagonally to retain the enclosing palace, whose
    // multipart footprint has its bounding centre inside the courtyard.
    constexpr Paint pool{0x193c42, glass}, pavingStone{0x9b9186}, inlay{0x756f6b};
    // Each clipped corner meets a shallow bevel. The outer slope disappears
    // into the map instead of exposing a vertical foundation on the low side.
    auto pavement = [&](Vec3 left, Vec3 right) {
        auto edge = [](Vec3 p, double s, double drop) { return paving(p * s) - up * drop; };
        auto a = paving(left), c = paving(right);
        b.triangle(paving({}), a, c, pavingStone);
        constexpr Paint rim[]{Paint{0x9e968c}, Paint{0x8f857d}, Paint{0x7d756c}, Paint{0x69635e}};
        for (int j = 1; j <= 4; j++) {
            auto d = edge(left, 1. + j * .04, .26 * j * j);
            auto e = edge(right, 1. + j * .04, .26 * j * j);
            b.quad(a, d, e, c, rim[j - 1]);
            a = d;
            c = e;
        }
    };
    for (int i = 0; i < 4; ++i) {
        auto n = ring(pi * (i * .5 + .25)), t = cross(up, n);
        pavement(n * 52. - t * 28., n * 52. + t * 28.);
        pavement(n * 52. + t * 28., n * 28. + t * 52.);
        auto line = [&](Vec3 a, Vec3 c, double w) {
            b.beam(paving(a) + up * .026, paving(c) + up * .026, w, .045, inlay);
        };
        for (int j = -12; j <= 12; ++j) {
            if (!j)
                continue;
            double offset = j * 3.8;
            line(t * offset, t * offset + n * std::min(52., 80. - std::abs(offset)), .091);
        }
        for (double side : {-1., 1.}) {
            auto u = t * side;
            if (side > 0)
                line((n + u) * 18., (n + u) * 40., .32);
            line(n * 18. + u * 5.26, n * 38. + u * 5.26, .26);
            line(n * 39.21, n * 39.21 + u * 39.21, .25);
        }
        auto center = n * 45.62;
        if (i != 2)
            glassPyramid(b, center + up * .23, 10.9, 5.69, 6);
        for (double sign : {-1., 1.}) {
            // Shallow triangular reflecting basins around the entrance.
            auto h = n * 20.1 + t * (sign * 6.4) + up * .18;
            auto p = h + t * (sign * 12.36), q = h + n * 17.21;
            auto basin = [&](Vec3 x, Vec3 y, Vec3 z) {
                x = paving(x);
                y = paving(y);
                z = paving(z);
                if (sign < 0)
                    b.triangle(x, y, z, pool);
                else
                    b.triangle(y, x, z, pool);
                b.beam(x, y, .39, .25, trim);
                b.beam(y, z, .39, .25, trim);
                b.beam(z, x, .39, .25, trim);
            };
            basin(h, p, q);
            basin(q + t * (sign * 1.91), p + n * 1.98, q + t * (sign * 28.92));
        }
    }
    // The 0.29 m plinth and 0.14 m cap bring the apex to 21.65 m above the court.
    glassPyramid(b, up * .29, 35.4, 21.22, 19);
}

constexpr Paint chalkstone{0xd0c4ab}, zincRoof{0x647281, steel}, stained{0x1d3451, glass},
    copperGreen{0x558474, steel};

void rose(Builder& b, Vec3 p, Vec3 n, double r) {
    auto t = cross(up, n);
    auto spoke = [&](double a) { return (t * std::cos(a) + up * std::sin(a)) * r; };
    b.tube(p, p + n * .18, r * 1.083, trim, 36, true);
    b.tube(p + n * .16, p + n * .31, r, stained, 36, true);
    p = p + n * .39;
    for (int i = 0; i < 36; ++i) {
        auto a = spoke(pi * i / 18), c = spoke(pi * (i + 1) / 18);
        auto d = spoke(pi * (i + .5) / 18);
        for (double h : {.16, .52, .9})
            bar(b, p + a * h, p + c * h, .136, trim);
        bar(b, p + a * .52, p + a, .164, ashlar);
        if (i % 2 == 0)
            bar(b, p + a * .15, p + a * .52, .18, trim);
        b.triangle(p + a * .66, p + d * .89, p + c * .66, i % 2 ? Paint{0x683956} : Paint{0x3b5d89});
    }
    b.tube(p, p + n * .11, r * .12, gold, 12, true);
}

void buttress(Builder& b, Vec3 foot, Vec3 n) {
    auto outer = foot + n * 23.3;
    b.beam(outer - n * 1.75, outer + n * 1.8, 1.92, 26., chalkstone);
    b.beam(outer - n * 1.75 + up * 14.6, outer + n * 1.8 + up * 14.6, 2.14, 1.13, trim);
    b.beam(outer - n * 1.13 + up * 16.74, outer + n * 1.25 + up * 16.74, 1.7, 8.4, ashlar);
    // Two flying ribs. The underside follows a quarter ellipse from
    // buttress to clerestory, leaving the tracery of the aisle exposed.
    for (int level = 0; level < 2; ++level) {
        auto start = foot + n * (level ? 23.35 : 22.84) + up * (level ? 18.5 : 11.2);
        double span = level ? 15.69 : 8.51, rise = level ? 12. : 8.;
        auto rib = [&](int j) {
            double t = j / 10.;
            return start - n * (span * t) + up * (rise * (1. - std::pow(1. - t, 1.52)));
        };
        for (int j = 0; j < 10; j++) {
            auto a = rib(j), c = rib(j + 1);
            b.beam(a, c, 1.18, 1.36, ashlar);
            b.beam(a + up * .88, c + up * .88, 1.38, .29, trim);
        }
    }
    b.beam(outer - n + up * 21.9, outer + n * 2.8 + up * 21.9, 1.08, .88, trim);
    b.tube(outer + up * 20., outer + up * 23.4, .72, portland, 8);
    spindle(b, outer + up * 23.38, 4.38, .97, 0, trim, 8);
}

void belfry(Builder& b, Vec3 center) {
    b.box(center + up * 54.4, 18.38, 27.41, 18.36, ashlar);
    for (double h : {44.11, 46.53, 66.45, 67.81})
        b.box(center + up * h, 19.12, .81, 19.12, trim);
    for (int i = 0; i < 4; i++) {
        auto n = ring(i * pi / 2), t = cross(up, n);
        auto face = center + n * 9.24;
        for (double side : {-1., 1.}) {
            auto base = face + t * (side * 3.48);
            lancet(b, base + up * 47.4, n, 4.91, 17.64);
            for (int j = 0; j < 12; j++) {
                auto p = base + n * .14 + up * (48.14 + j * 1.04);
                bar(b, p - t * 2.15, p + t * 2.15, .18, lead);
            }
        }
        for (double offset : {-8., 0., 8.}) {
            auto p = face + t * offset;
            b.box(p + up * 55.76, 1.35, 20.72, 1.35, chalkstone);
            b.box(p + up * 65.78, 1.96, 1.27, 1.96, trim);
        }
        for (int j = -6; j <= 6; ++j) {
            auto a = face + t * (1.39 * j);
            b.box(a + up * 68.47, .37, .91, .37, trim);
        }
        bar(b, face - t * 9.49 + up * 68.91, face + t * 9.49 + up * 68.91, .29, trim);
    }
    b.box(center + up * 68.11, 17.64, .36, 17.64, zincRoof);
}

void notreDameFront(Builder& b) {
    constexpr double west = -70.17;
    auto n = east * (-1.);
    auto face = east * west;
    b.box({-60.11, 16.7, 0}, 20.12, 55.42, 46.72, chalkstone);
    for (double h : {2.65, 13.19, 17.5, 32.47, 43.04})
        b.box({-60.28, h, 0}, 21.3, .82, 47.78, trim);
    for (double s : {-1., 1.}) {
        belfry(b, {-60.1, 0, s * 13.79});
        for (double z : {8.2, 22.31}) {
            auto p = face + south * (s * z);
            b.box(p + up * 19.49, 2., 42.6, 2.17, ashlar);
            b.box(p + up * 12.34, 3., 26.4, 2.39, trim);
            for (double h : {13., 17.72, 31.9, 41.76})
                b.box(p + up * h, 2.79, .77, 2.73, marble);
            spindle(b, p + up * 41.91, 4.5, 1.48, 0, trim, 6);
        }
        auto side = face + south * (s * 14.92);
        for (double offset : {-1.94, 1.94})
            lancet(b, side + south * offset + up * 19.4, n, 3.11, 10.24, stained);
        auto wall = south * (s * 23.43);
        for (int j = 0; j < 3; j++) {
            auto p = wall + east * (-66.4 + j * 6.19);
            lancet(b, p + up * 5.28, south * s, 3.8, 8.2, stained);
            lancet(b, p + up * 19.4, south * s, 3.62, 10.26, stained);
            b.box(p + east * 2.75 + up * 21.23, 1.06, 41., 1.3, trim);
        }
    }
    for (int i = -1; i <= 1; ++i) {
        auto p = face + south * (i * 14.86) + up * .44;
        for (int j = 0; j < 4; ++j) {
            auto color = j == 3 ? umbra : (j % 2 ? ashlar : recess);
            lancet(b, p + n * (.03 + j * .11), n, 10.89 - j * 1.43, (i ? 11.47 : 13.36) - 1.35 * j, color);
        }
        b.box(p + n * .53 + up * 3.41, .61, 6.91, .53, trim);
    }
    for (int i = 0; i < 28; ++i) {
        auto p = face + south * ((i - 13.5) * 1.59) + n * .38;
        b.box(p + up * 15.29, .96, 3.11, 1.31, recess);
        b.taper(p + n * .5 + up * 13.73, p + n * .5 + up * 16.47, .57, .89, .59, .46, trim);
        spindle(b, p + n * .51 + up * 16.44, .56, .34, .19, trim, 6);
    }
    rose(b, face + up * 25.18, n, 5.11);
    for (int j = -10; j <= 10; j++)
        lancet(b, face + south * (j * 2.12) + up * 33.43, n, 1.59, 8.76, recess);
}

void fleche(Builder& b) {
    // Octagonal lantern and slender lead spire over the crossing.
    b.tube(up * 41., up * 50.41, 3.78, zincRoof, 8, true);
    b.tube(up * 49.8, up * 60.03, 2.44, shadow, 8, true);
    for (double y : {49.56, 54.19, 59.34})
        b.tube(up * y, up * (y + .72), 3.88, lead, 8, true);
    spindle(b, up * 59.97, 32.85, 3.47, .21, zincRoof, 8);
    for (int k = 0; k < 8; k++) {
        auto n = ring(k * pi / 4);
        bar(b, n * 3.57 + up * 50., n * 3.31 + up * 59.77, .54, trim);
        bar(b, n * 3.58 + up * 59.92, n * .27 + up * 92.81, .21, lead);
        spindle(b, n * 3.51 + up * 57.5, 7.25, .56, 0, lead, 6);
        if (k % 2 == 0)
            continue;
        auto p = n * 3.8 + up * 49.41, c = n * 11.35 + up * 33.54;
        b.beam(p, c, 1.71, 1.26, zincRoof);
        for (int j = 0; j < 4; ++j) {
            auto a = mix(p, c, .22 * j + .17);
            b.tube(a, a + up * 2.64, .34, copperGreen, 7, true);
            spindle(b, a + up * 2.63, .81, .4, .16, copperGreen, 7);
        }
    }
    b.tube(up * 92.74, up * 96., .133, gold, 7, true);
    b.box(up * 94.44, 1.77, .21, .21, gold);
}

void notreDame(Builder& b) {
    constexpr double apse = 38.57;
    auto tip = east * apse;
    b.box({-3.04, .1, 0}, 85.22, 25.96, 43.08, chalkstone);
    b.tube(tip - up * 12.87, tip + up * 13.22, 21.54, chalkstone, 24, true);
    b.taper({-3.04, 13., 0}, {-3.04, 18.35, 0}, 85.22, 43.42, 85.22, 28., zincRoof);
    spindle(b, tip + up * 13., 5.36, 21.79, 14., zincRoof, 24);
    b.box({-4.75, 12.32, 0}, 87.48, 18.72, 28.89, ashlar);
    b.tube(tip + up * 13., tip + up * 21.69, 14.44, ashlar, 24, true);
    b.taper({-4.75, 21.64, 0}, {-4.75, 24.46, 0}, 87.48, 29.41, 87.48, 15.44, zincRoof);
    spindle(b, tip + up * 21.64, 2.82, 14.74, 7.72, zincRoof, 24);
    b.box({-5.71, 21.45, 0}, 88.56, 23.69, 15.55, chalkstone);
    b.tube(tip + up * 18., tip + up * 33.41, 7.78, chalkstone, 24, true);
    b.taper({-5.71, 33.22, 0}, {-5.71, 45.14, 0}, 88.56, 16.12, 88.56, .27, zincRoof);
    spindle(b, tip + up * 33.22, 11.92, 8.06, 0, zincRoof, 24);
    b.box({-5.71, 45.14, 0}, 88.56, .53, .58, lead);
    for (double s : {-1., 1.}) {
        auto n = south * s;
        for (int j = -7; j <= 6; j++) {
            if (j == 0 || j == -1)
                continue;
            auto p = east * (j * 6.68 + 3.34);
            if (j != 6)
                buttress(b, p, n);
            if (j >= 5)
                continue;
            p = p + east * 3.34;
            if (std::abs(p.x) < 9.)
                continue;
            lancet(b, p + n * 21.58 + up * 1.32, n, 3.52, 10.68, stained);
            lancet(b, p + n * 14.54 + up * 16.69, n, 2.81, 4.57, stained);
            lancet(b, p + n * 7.82 + up * 24.51, n, 3.61, 7.74, stained);
            bar(b, p + n * 8.11 + up * 33.32, p + up * 45.13, .17, lead);
        }
    }
    for (int j = -4; j <= 4; ++j) {
        auto n = ring(j * pi / 9.);
        buttress(b, tip, n);
        auto m = ring((j + .5) * pi / 9.);
        lancet(b, tip + m * 21.56 + up * 1.3, m, 3.62, 10.81, stained);
        lancet(b, tip + m * 14.46 + up * 16.72, m, 2.88, 4.44, stained);
        lancet(b, tip + m * 7.8 + up * 24.49, m, 1.81, 7.79, stained);
        bar(b, tip + n * 8.11 + up * 33.18, tip + up * 45.14, .19, lead);
    }
    // Transept and matching gables at the north and south rose windows.
    b.box(up * 10.42, 15.87, 45.84, 48.53, chalkstone);
    b.taper(up * 33.31, up * 45.2, 16.77, 48.51, .38, 48.51, zincRoof);
    for (double s : {-1., 1.}) {
        auto n = south * s, p = n * 24.32;
        b.box(p + up * 14.2, 15.39, .79, .87, trim);
        b.box(p + up * 30.18, 15.39, .79, .87, trim);
        lancet(b, p + n * .23 + up * .4, n, 7.8, 12.62, umbra);
        rose(b, p + n * .35 + up * 22.33, n, 6.32);
        auto u = cross(up, n) * 8.1;
        auto top = p + up * 45.4;
        b.triangle(p - u + up * 33., p + u + up * 33., top, ashlar);
        for (double side : {-1., 1.}) {
            auto a = p + u * side;
            b.beam(a + up * 33.24, top, .57, .51, trim);
            b.tube(a - up * 12.55, a + up * 35.8, 1.42, portland, 8, true);
            spindle(b, a + up * 35.71, 5.43, 1.5, 0, zincRoof, 8);
        }
        for (int j = -4; j <= 4; ++j)
            lancet(b, p + east * (j * 1.37) + up * 31.04, n, .92, 9.56 - std::abs(j) * 1.55, recess);
    }
    notreDameFront(b);
    fleche(b);
}
constexpr Sight sights[]{
    {"Eiffel Tower", "Paris", {48.858260, 2.294499, 330.}, 62.5, 104., 44.3, 0., eiffel},
    {"Tower Bridge", "London", {51.505516, -.075365, 76.5}, 21, 166, 22.65, 0., towerBridge, true},
    {"London Eye", "London", {51.503340, -.119678, 135.}, 43, 67, observation::bearing, 0., londonEye},
    {"Elizabeth Tower (Big Ben)", "London", {51.500701, -.124573, 96.34}, 8.7, 8.7, 6.6, 0., elizabeth},
    {"Palace of Westminster", "London", {51.499427, -.12465, 120.5}, 87., 149., 6.8, 0., palaceOfWestminster},
    {"County Hall", "London", {51.5019653, -.1188803, 56.1}, 55., 115., 10.9, 0., countyHall},
    {"The Gherkin", "London", {51.514475, -.080332, 180.}, 28.5, 28.5, 0., 12., gherkin},
    {"The Shard", "London", {51.504510, -.086510, 309.6}, 30, 30, 33.7, 20., shard},
    {"St Paul's Cathedral", "London", {51.513786, -.098311, 111.}, 86.2, 43.5, -6.3, 0., stPauls},
    {"Arc de Triomphe", "Paris", {48.873778, 2.295038, 49.54}, 25.4, 14., -64.6, 0., arcDeTriomphe},
    {"Louvre Pyramid", "Paris", {48.861012, 2.335854, 21.99}, 34.4, 34.4, 65.6, 0., louvre},
    {"Notre-Dame de Paris", "Paris", {48.852993, 2.349953, 96.}, 69., 29., 24.7, 0., notreDame},
};
} // namespace
std::span<const Sight> europeanLandmarks() {
    return sights;
}
} // namespace frog
