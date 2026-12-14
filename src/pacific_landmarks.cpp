#include "city_landmarks.hpp"
#include "clock_hands.hpp"
#include <algorithm>

namespace frog {
namespace {
using namespace architecture;

constexpr Paint graphite{0x38434a, steel}, aluminium{0xcdd1cc, steel}, slate{0x345163, glass},
    blue{0x315269, office}, warm{0xf6d69f, litOffice}, cool{0xcfebf1, litOffice}, gold{0xc48a37, steel},
    concrete{0xc9c4b8}, granite{0x948f88}, shadow{0x293237};
constexpr Paint orange{0xf05526, steel}, enamel{0xfff1da, steel}, sodium{0xff9329, lamp},
    amber{0xffb94b, lamp}, orangeGlow{0xff6727, lamp};
constexpr Vec3 east{1, 0, 0}, south{0, 0, 1};

Vec3 mix(Vec3 a, Vec3 b, double t) {
    return a + (b - a) * t;
}

// Keep adjacent office panes in groups. Individual panes retain independent
// blinds through Builder's UV seed, including those in the same lit room.
Paint window(int floor, int bay, Paint unlit = blue) {
    unsigned key = unsigned(floor) * 7741u + unsigned(bay / 3) * 3517u;
    key ^= key >> 5;
    return key % 13 < 4 ? (key % 5 ? cool : warm) : unlit;
}

void footTown(Builder& b) {
    b.box({0, 5.6, 3.7}, 74, 22.8, 50, {0x68635f, facade});
    b.box({0, 17.2, 3.7}, 75, 1, 51, graphite);
    for (double y : {5., 9., 13.})
        b.box({0, y, 3.7}, 74.6, .7, 50.6, aluminium);
    for (int s : {-1, 1}) {
        b.box({0, 18., 3.7 + s * 25.1}, 75, 1.2, .45, iron);
        b.box({s * 37.2, 18., 3.7}, .45, 1.2, 50., iron);
        for (int i = 0; i < 6; ++i) {
            double x = i * 6. - 15;
            b.box({x, 18.5, s * 16.5 + 3.7}, 5.4, 2.3, 3.8, zinc);
            b.tube({x, 19.6, s * 16.5 + 3.7}, {x, 19.9, s * 16.5 + 3.7}, 1.45, iron, 10, true);
        }
        for (int t : {-1, 1})
            b.taper({s * 41., -8, t * 41.}, {s * 40.7, 7., t * 40.7}, 9, 9, 7, 7, concrete);
    }
    // Lift and open return stair inside the four lattice faces.
    b.box(up * 69, 9.8, 104., 8.2, graphite);
    for (int s : {-1, 1}) {
        for (int i = -2; i <= 2; ++i)
            b.box({2.37 * i, 69., s * 4.11}, .26, 104., .25, orange);
        b.box({s * 4.94, 69, 0}, .15, 104, 5.5, slate);
    }
    for (int k = 0; k < 34; ++k) {
        double y = 18. + k * 3.;
        Vec3 a{-4.9, y, 5.05}, c{4.9, y + 1.5, 5.05};
        b.beam(a, c, 1.55, .32, orange);
        b.beam(c, a + up * 3., 1.55, .32, orange);
        b.box({0, y, 0}, 11.3, .28, 11.9, rust);
    }
    b.box(up * 176., 3.65, 94., 3.65, slate);
}

struct Station {
    double y, r;
};
void towerBase(Builder& b, Vec3 n, Vec3 t) {
    // Each open foot is itself a tapered four-chord truss. The outer
    // chords continue above the arch into the square tower.
    constexpr Station base[]{{7, 42}, {14, 38.5}, {22, 34.9}, {29, 32.1}, {36, 29.5}};
    constexpr double widths[]{3, 4.55, 6.5, 8.8, 11.6};
    for (int k = 0; k < 4; ++k) {
        auto leg = [&](int i, int x, int z) {
            return up * base[i].y + n * (base[i].r - widths[i] * z) + t * (base[i].r - widths[i] * x);
        };
        for (int x : {0, 1})
            for (int z : {0, 1}) {
                auto a = leg(k, x, z);
                b.beam(a, leg(k + 1, x, z), .79, .86, x || z ? orange : sodium);
                for (auto q : {leg(k + 1, 1 - x, z), leg(k + 1, x, 1 - z)})
                    b.beam(a, q, .3, .34, (k == 0 && !x) ? sodium : vermilion);
                b.beam(a, leg(k, 1 - z, x), .48, .43, k ? orange : amber);
                if (k == 0)
                    b.box(a + up * .54, .54, 1.2, .58, amber);
            }
    }
    for (int s : {-1, 1}) {
        auto arch = [&](int i) {
            double x = i / 8.;
            return t * (s * 26 * x) + n * (29.6 + 4.9 * x * x) + up * (36. - 13 * x * x);
        };
        for (int i = 0; i < 8; ++i) {
            auto a = arch(i), q = arch(i + 1);
            b.beam(a, q, .64, .69, orange);
            if (i)
                b.beam(q, t * dot(t, a) + n * 29.5 + up * 36., .25, .23, rust);
            b.beam(q, t * dot(t, q) + n * 29.5 + up * 36., .29, .3, orange);
        }
    }
}

void tokyoTower(Builder& b) {
    footTown(b);
    constexpr Station levels[]{{36, 29.5},  {44, 26.8},   {53, 23.9},   {61, 21.65}, {69, 19.7},
                               {77, 17.9},  {86, 16.2},   {96, 14.6},   {106, 13.2}, {116, 12.05},
                               {121, 11.6}, {130, 10.85}, {143, 10.25}, {156, 9.62}, {166, 9.05},
                               {176, 8.52}, {186, 7.98},  {196, 7.39},  {206, 6.74}, {216, 6.13},
                               {223, 5.73}, {228, 5.4},   {235, 4.91},  {242, 4.48}};
    for (int side = 0; side < 4; ++side) {
        auto n = ring(side * pi * .5), t = cross(up, n);
        towerBase(b, n, t);
        for (size_t k = 1; k < std::size(levels); ++k) {
            auto [y0, r0] = levels[k - 1];
            auto [y1, r1] = levels[k];
            if (y0 == 121 || y0 == 223)
                continue;
            bool low = y0 < 121, ivory = (y0 >= 156 && y0 < 186) || y0 >= 216;
            // Floodlight banks project up each tier. Keep a darker bay above
            // each pool of amber, including a break under the main deck.
            bool lit = y0 == 36 || y0 == 53 || y0 == 86 || y0 == 130 || y0 == 156 || y0 == 186 || y0 == 216 ||
                       y0 == 228;
            Paint chord = ivory ? enamel : orange, brace = ivory ? whiteSteel : vermilion;
            Paint light = ivory ? amber : sodium;
            double w = low ? .78 : .52;
            auto from = [&](double u) { return (n + t * u) * r0 + up * y0; };
            auto to = [&](double u) { return (n + t * u) * r1 + up * y1; };
            b.beam(from(1), to(1), w, w, chord);
            b.beam(from(1) + (n + t) * (.44 * w), to(1) + (n + t) * (.44 * w), w * .52, w * .49,
                   lit   ? light
                   : low ? chord
                         : orangeGlow);
            b.beam(from(-1), from(1), w, w * .85, lit ? light : chord);
            b.beam(from(1), from(0) - n * (1.7 * w), .36, .38, brace);
            b.beam(from(0) - n * (1.7 * w), from(-1), .36, .38, brace);
            int count = y0 < 69 ? 4 : 2;
            for (int j = 0; j < count; ++j) {
                double u = 2. * j / count - 1., v = 2. * (j + 1) / count - 1.;
                b.beam(from(u), to(v), w * .63, w * .61, lit && !low ? light : chord);
                b.beam(from(v), to(u), w * .54, w * .55, !low ? (lit ? light : orangeGlow) : brace);
                if (j)
                    b.beam(from(u), to(u), .33, .33, lit ? light : chord);
                b.beam(from((u + v) * .5), to((u + v) * .5), .22, .22, brace);
                if (low) {
                    auto mid = mix(from(u), to(v), .5);
                    b.beam(mid, mix(from(u), to(u), .5), .24, .24, lit ? orangeGlow : orange);
                    b.beam(mid, mix(from(v), to(v), .5), .24, .24, orange);
                }
            }
            if (lit) {
                b.beam(from(-1) + up * 1.3, from(1) + up * 1.3, .32, .33, brace);
                b.beam(from(-1) + n * .4, from(1) + n * .4, .19, .2, light);
                b.box(from(1) + up * .7, 1.2, 1.35, 1.2, chord);
                for (double u : {-.8, -.22, .22, .8}) {
                    auto p = from(u) + up * .85;
                    b.beam(p, p + n * .66, .74, .53, graphite);
                    b.beam(p + n * .65, p + n * .89, .69, .46, amber);
                }
            }
        }
    }
    // Two tiers of rectangular glazing below a broad flat roof.
    b.taper(up * 117.6, up * 120.6, 25., 25., 30., 30., aluminium);
    b.box(up * 125., 29.7, 9.8, 29.7, slate);
    b.box(up * 121.1, 30.3, .19, 30.3, sodium);
    for (double y : {120.45, 124.7, 129.3})
        b.box(up * y, 30.25, .85, 30.25, enamel);
    b.box(up * 130., 30.3, .44, 30.3, iron);
    for (int i = 0; i < 4; ++i) {
        auto n = ring(i * pi * .5), t = cross(up, n);
        for (int j = -12; j <= 12; ++j) {
            Vec3 p = t * (j * 1.217) + n * 14.9;
            b.beam(p + up * 120., p + up * 129.6, .18, .23, whiteSteel);
            if (j == 12)
                continue;
            for (double y : {120.9, 125.2})
                b.panel(p + t * .608 + up * (y + 1.79), t * .604, up * 1.77, (j % 5) ? blue : warm);
        }
        b.box((n + t) * 14.7 + up * 130.6, .52, .6, .52, redLight);
        // Narrow banks of aerials on the red and white upper bays.
        for (double y : {132., 159., 191., 219.}) {
            auto p = n * (y < 150 ? 10.65 : y < 180 ? 9.55 : y < 210 ? 7.8 : 6.3) + up * y;
            for (int j = -3; j <= 3; j += 2) {
                auto a = p + t * (j * 1.26);
                b.beam(a, a + up * 4. - n * .18, .94, .48, whiteSteel);
            }
        }
    }
    auto drum = [&](double y, double end, double r, Paint p) { b.tube(up * y, up * end, r, p, 24, true); };
    drum(222., 228.6, 6.9, pierEdge);
    drum(223., 227., 7.12, slate);
    for (double y : {222.6, 227.35})
        drum(y, y + .39, 7.31, sodium);
    for (int i = 0; i < 20; i++) {
        auto v = ring(i * pi / 10., 7.12);
        b.beam(v + up * 223., v + up * 227., .21, .22, zinc);
    }
    drum(240., 253., 6.05, enamel);
    drum(246., 253.3, 6.1, orange);
    for (int i = 0; i < 12; ++i) {
        double y = 240. + 1.12 * i;
        drum(y, y + .39, 6.46, i == 2 || i == 5 ? amber : i < 6 ? aluminium : vermilion);
    }
    for (int i = 0; i < 4; ++i) {
        Vec3 n = ring(i * pi * .5), t = cross(up, n);
        b.beam(n * 5.7 + up * 253., n * 2.1 + up * 257., .38, .37, orange);
        for (int j = 0; j < 15; ++j) {
            double y = 253. + 4. * j, a = 2.04 - .05 * j, c = a - .05;
            auto p = n + t, q = n - t;
            Paint paint = (j >= 5 && j < 13) ? enamel : orange;
            b.beam(p * a + up * y, p * c + up * (y + 4), .29, .33, j < 12 ? amber : paint);
            b.beam(q * a + up * y, p * a + up * y, .23, .26, paint);
            b.beam(p * a + up * y, q * c + up * (y + 4), .21, .23, paint);
            b.beam(q * a + up * y, p * c + up * (y + 4), .21, .23, paint);
        }
    }
    drum(253, 274, 1.5, orange);
    drum(274, 304, 1.24, amber);
    for (int j = 0; j < 6; ++j)
        drum(275. + j * 4.6, 276.25 + j * 4.6, 1.93, aluminium);
    drum(304, 313, 1.13, orange);
    b.tube(up * 313., up * 332.5, .5, orange, 10, true);
    b.box(up * 332.7, .61, .6, .61, redLight);
}

// Tange's school has three classroom wings around a triangular core.
// A round glazed atrium fills each gap between the diamond screens.
void cocoon(Builder& b) {
    constexpr Paint silk{0xf3f1e5, steel}, atrium{0x2e506b, glass};
    constexpr int floors = 50, panes = 12, arc = 8;
    constexpr double half = 12.67, height = 198.;

    b.tube(up * (-7.), up * 1.3, 15.35, iron, 24, true);
    for (int k = 0; k < 3; ++k) {
        const Vec3 n = ring(pi + k * (2. * pi / 3)), t = cross(up, n);
        auto radius = [](int f) {
            double x = 2. * f / floors - 1.;
            return 8.34 + 15.6 * (1. - x * x);
        };
        auto point = [&](int f, double u) {
            return n * radius(f) + t * (half * u) + up * (height * f / floors);
        };
        auto curve = [&](int f, int j) {
            double a = std::atan2(half, radius(f)), u = double(j) / arc;
            double angle = std::lerp(a, 2 * pi / 3. - a, u);
            double r = std::hypot(half, radius(f)) - (radius(f) - 8.) * .28 * std::sin(pi * u);
            return (n * std::cos(angle) + t * std::sin(angle)) * r + up * (height * f / floors);
        };
        for (int f = 0; f < floors; ++f) {
            for (int j = 0; j < panes; ++j) {
                double a = 2. * j / panes - 1., c = a + 2. / panes;
                b.quad(point(f, a), point(f, c), point(f + 1, c), point(f + 1, a), window(f, j + 13 * k));
            }
            for (int j = 0; j < arc; ++j) {
                auto a = curve(f, j), q = curve(f, j + 1);
                b.quad(a, q, curve(f + 1, j + 1), curve(f + 1, j), atrium);
                if (f % 3 == 1)
                    b.beam(a, q, .26, .44, f % 9 == 4 ? rust : iron);
                if (j > 0)
                    b.beam(a, curve(f + 1, j), .12, .16, zinc);
            }
            b.beam(point(f, -1), point(f, 1), .2, .17, graphite);
            for (int s : {-1, 1})
                b.beam(point(f, s), point(f + 1, s), .45, .55, silk);
            // Stagger a second set of narrower strands over the main weave.
            for (int j = 0; j < 6; ++j) {
                double a = j / 3. - 1., c = (j + 1) / 3. - 1.;
                b.beam(point(f, a) + n * .18, point(f + 1, c) + n * .18, .58, .47, silk);
                b.beam(point(f, c) + n * .24, point(f + 1, a) + n * .24, .55, .44, silk);
                b.beam(point(f, a) + n * .22, point(f + 1, (a + c) * .5) + n * .22, .22, .28, whiteSteel);
                b.beam(point(f, c) + n * .22, point(f + 1, (a + c) * .5) + n * .22, .22, .28, whiteSteel);
            }
        }
        auto a = point(floors, -1), q = point(floors, 1);
        b.triangle(up * height, a, q, iron);
        for (int j = 0; j < arc; ++j)
            b.triangle(up * height, curve(floors, j), curve(floors, j + 1), iron);
        double inset = radius(floors) - half / std::sqrt(3.);
        auto p = a + up * 5.65 - n * inset, v = q + up * 5.65 - n * inset;
        for (int j = 0; j < arc; ++j)
            b.triangle(v, curve(floors, j), curve(floors, j + 1), graphite);
        b.quad(a, q, v, p, graphite);
        b.triangle(up * 203.65, p, v, aluminium);
        b.beam(p - up * .18, v - up * .18, .31, .36, silk);
        b.box(p - up * .26, .57, .52, .57, redLight);
    }
    // Low egg-shaped auditorium east of the tower. Alternating triangular
    // panes follow the same meridians all the way to the small skylight.
    constexpr int slices = 22, rings = 14;
    auto shell = [](int j, int k) {
        double latitude = std::lerp(-1.33, 1.43, double(k) / rings);
        auto p = ring((j + .5 * k) * 2. * pi / slices, std::cos(latitude));
        return Vec3{37.6 + p.x * 14.15, 20. + 26. * std::sin(latitude), -.8 + p.z * 23.8};
    };
    for (int j = 0; j < slices; ++j) {
        for (int k = 0; k < rings; ++k) {
            Vec3 a = shell(j, k), q = shell(j + 1, k), d = shell(j, k + 1), c = shell(j + 1, k + 1);
            b.triangle(a, q, d, k % 3 ? slate : iron);
            b.triangle(d, q, c, silk);
        }
        b.triangle({37.6, 46., -.8}, shell(j, rings), shell(j + 1, rings), slate);
    }
}

// The municipal building progressively exchanges square quoins for paired
// oblique walls. Each array runs from one cardinal axis to the next.
struct PlanPoint {
    double u, v;
};
void cityHall(Builder& b) {
    constexpr Paint ash{0xa19e99}, travertine{0xbab8b5}, inlay{0x716f6f}, greyGlass{0x344c59, office};
    constexpr PlanPoint foot[]{{23, 0},      {23, 10.4}, {16.6, 10.4}, {16.6, 16.6},
                               {10.4, 16.6}, {10.4, 23}, {0, 23}};
    constexpr PlanPoint neck[]{{23, 0},      {23, 7.2},    {19.8, 7.2},  {19.8, 10.4},
                               {16.6, 10.4}, {16.6, 16.6}, {10.4, 16.6}, {10.4, 19.8},
                               {7.2, 19.8},  {7.2, 23},    {0, 23}};
    constexpr PlanPoint shoulders[]{{18.9, 0},   {22.1, 3.2}, {16.6, 8.7}, {16.6, 16.6},
                                    {8.7, 16.6}, {3.2, 22.1}, {0, 18.9}};
    constexpr PlanPoint crown[]{{18.9, 0}, {22.1, 3.2}, {3.2, 22.1}, {0, 18.9}};
    auto wall = [&](Vec3 a, Vec3 q, double low, double high, int rows) {
        Vec3 t = unit(q - a), n = cross(t, up);
        double w = length(q - a), h = (high - low) / rows;
        int bays = std::max(1, int(std::round(w / 2.27)));
        bool cap = low >= 207;
        b.quad(a + up * low, q + up * low, q + up * high, a + up * high, cap ? inlay : ash);
        for (int j = 0; j < bays; ++j) {
            double u = (j + .5) / bays;
            Vec3 p = mix(a, q, u);
            bool rib = (j == 0 || j == bays - 1 || j % 5 == 2);
            if (rib) {
                auto v = mix(a, q, double(j) / bays);
                b.beam(v + up * low, v + up * high, .38, .46, cap ? ash : travertine);
            }
            for (int k = 0; k < rows; ++k) {
                auto pane = p + up * (low + (k + .5) * h);
                double d = w / (2 * bays);
                bool narrow = (k % 5 == 4 || (cap && k > 4));
                auto material = window(k + int(low), j + int(w), greyGlass);
                if (narrow)
                    b.panel(pane + n * .04, t * d, up * (h * .45), rib ? travertine : inlay);
                b.panel(pane + n * .10, t * (d * (narrow ? .64 : .78)), up * (h * (narrow ? .19 : .31)),
                        material);
            }
        }
        b.beam(a + up * (high - .4), q + up * (high - .4), .63, .82, travertine);
    };
    for (int s : {-1, 1}) {
        Vec3 base = south * (s * 32.);
        auto tier = [&](std::span<const PlanPoint> profile, double low, double high, int rows) {
            for (int i = 0; i < 4; ++i) {
                auto n = ring(i * pi * .5), t = cross(up, n);
                auto at = [&](PlanPoint p) { return base + n * p.u + t * p.v; };
                for (size_t j = 1; j < profile.size(); ++j) {
                    auto a = at(profile[j - 1]), q = at(profile[j]);
                    wall(a, q, low, high, rows);
                    b.triangle(base + up * high, a + up * high, q + up * high, iron);
                    b.triangle(base + up * low, q + up * low, a + up * low, iron);
                }
            }
        };
        tier(foot, -7., 133., 28);
        tier(neck, 133., 176., 9);
        tier(shoulders, 176., 207., 6);
        tier(crown, 207., 239.7, 7);
        for (int i = 0; i < 4; ++i) {
            auto n = ring(i * pi * .5), t = cross(up, n);
            // Deep shadowed slot at each corner, framed by tall stone fins.
            for (int sign : {-1, 1}) {
                auto p = base + n * 22.05 + t * (sign * 3.14);
                b.beam(p + up * 176., p + up * 242., .92, 1.1, ash);
                b.beam(p + up * 239., base + up * 239. + t * (sign * 4.), .65, .81, ash);
            }
            b.beam(base + n * 21.9 + up * 240., base + t * 21.9 + up * 240., .7, 1.25, travertine);
            b.box(base + n * 22.1 + up * 241.4, .55, .6, .55, redLight);
            b.box(base + (n + t) * 5. + up * 240.5, 8., 1.8, 8., zinc);
        }
        b.tube(base + up * 239., base + up * 243.4, 2.7, zinc, 12, true);
        // The rooftop radio plant sits behind the parapets.
        for (int j : {-1, 1}) {
            auto aerial = base + east * (j * 8.) + south * (s * 4.);
            b.tube(aerial + up * 241., aerial + up * 247., .19, iron, 6, true);
            for (int h = 242; h < 247; h += 2)
                b.beam(aerial + up * h - east * 1.2, aerial + up * h + east * 1.2, .14, .17, graphite);
            b.box(aerial + up * 247., .41, .45, .41, redLight);
        }
        // Central lintel and horizontal gallery spanning the two towers.
        auto n = east * double(s), t = cross(up, n);
        wall(n * 16.7 - t * 21.7, n * 16.7 + t * 21.7, -7., 133., 28);
        for (double y : {33., 61., 96., 119., 131.})
            b.beam(n * 17. + up * y - t * 20.9, n * 17. + up * y + t * 20.9, 1.2, 1.44, ash);
        for (int i = -4; i <= 4; i += 2)
            b.box(n * 16.92 + t * (i * 4.4) + up * 78., .92, 106., .82, travertine);
        b.box(n * 17. + up * 39., 2., 23., 27., ash);
        b.box(n * 18.06 + up * 39., .22, 17., 22., greyGlass);
        for (int i = -5; i <= 5; ++i)
            b.box(n * 18.34 + t * (i * 2.) + up * 39., .65, 18., .5, concrete);
    }
    b.box(up * 132.5, 33.4, 1.1, 43.4, granite);
    b.box(up * 135., 22., 4., 24., iron);
    for (int i = -2; i <= 2; ++i)
        b.box({i * 4.1, 137., 0}, 3.6, 1.7, 15., zinc);
}

// Shinjuku Gyoen looks along the equipment floors on the east side.
// From the station, the dark projecting piers and the clock face north.
void yoyogi(Builder& b) {
    constexpr Paint stone{0xb0aaad}, tile{0x7e7378}, band{0x69595e}, grey{0xd6d4d4};
    constexpr Paint joint{0x535258}, aluminiumRail{0xa8a6a8,steel}, panel{0xf2f0f4};
    constexpr Paint teal{0x6190a6,glass}, blueGrey{0x8299a9}, blackGlass{0x293342,glass};
    auto& vertices=b.meshes.back().vertices;
    auto tag=[&](size_t start,uint32_t code){
        for(size_t j=start;j<vertices.size();++j)vertices[j].material |= code;
    };
    b.box({0,2,0},37.2,15.,43.,grey);
    b.box({0,9.7,0},36.4,1.6,41.,aluminiumRail);
    b.box(up*66.,35.2,134.,29.2,stone);
    b.box(up*65.,29.6,132.,38.4,tile);
    for(int sign:{-1,1}){
        Vec3 n=east*sign,t=cross(up,n);
        // The rows are broken into groups of three narrow glazing units.
        // Dark grilles interrupt the blue glass at equipment levels.
        for(int row=0;row<26;row++){
            double y=11.7+4.65*row;
            bool vent=row==3 || row==13 || row==14 || row==19;
            auto center=n*17.66+up*y;
            b.panel(center,t*14.03,up*1.09,joint);
            for(int col=-7;col<=7;col++){
                auto p=center+t*(col*1.861)+n*.04;
                uint32_t key=unsigned((row+11)*29+col)*0xb7d51d55u;
                Paint tint=vent?blackGlass:((key>>29)<3 ? teal:blueGrey);
                b.panel(p,t*.861,up*1.009,tint);
                if(vent){
                    b.panel(p+n*.02,t*.862,up*.076,iron);
                }else if((key&31)<3){
                    b.panel(p+up*.79+n*.02,t*.84,up*.18,concrete);
                }
            }
        }
        for(int j=-8;j<=8;j++){
            double offset=j*1.80;
            bool deep=j%3==0;
            b.box(n*17.8+south*offset+up*70.,deep?.53:.31,124.,deep?.30:.116,deep?grey:aluminiumRail);
        }
        for(int edge:{-1,1}){
            b.box(n*17.21+south*(edge*15.85)+up*69.,1.18,130.,3.1,tile);
            b.box(n*17.79+south*(edge*16.82)+up*69.,.16,129.,.91,stone);
            b.box(n*17.83+south*(edge*14.44)+up*69.,.24,129.,.43,grey);
            b.beam(n*17.53+south*(edge*17.39)+up*70.,
                   n*14.8+south*(edge*19.16)+up*70.,.52,124.,joint);
        }
        // Ribbed equipment galleries in the open space below the crown.
        b.box(n*15.14+up*136.,1.48,7.66,19.8,graphite);
        for(double u:{-11.4,-6.84,6.84,11.4}){
            Vec3 p=n*17.65+south*u;
            b.box(p+up*135.3,.53,18.,.49,grey);
            b.beam(p+up*144.06,p+up*144.06-n*7.2,.51,.51,grey);
            for(int k=0;k<3;k++){
                auto q=p+up*(134.55+3.6*k);
                b.beam(q,q+up*2.7-n*5.,.17,.20,aluminiumRail);
            }
        }
        for(double z:{-1.16,1.16})
            b.box(n*17.4+south*z+up*133.,.41,6.,.21,grey);
        auto front=south*sign;
        for(int edge:{-1,1}){
            b.box(front*19.19+east*(edge*10.69)+up*68.,6.93,131.,2.84,tile);
            b.box(front*21.03+east*(edge*3.82)+up*69.,5.,132.,2.97,band);
            for(int j=0;j<6;j++){
                b.box(front*22.56+east*(edge*(1.44+.92*j))+up*69.,.051,131.4,.09,joint);
            }
            b.box(front*20.98+east*(edge*6.61)+up*69.,1.07,130.7,.4,graphite);
            for(int j=0;j<23;j++){
                double y=12.1+5.34*j;
                b.box(front*21.21+east*(edge*6.61)+up*y,.92,2.81,.085,teal);
                b.box(front*22.55+east*(edge*3.82)+up*(y+2.24),4.96,.073,.057,joint);
            }
        }
        b.box(front*22.09+up*70.7,2.46,125.,.57,teal);
        for(int j=0;j<46;j++)
            b.box(front*22.4+up*(11.2+2.7*j),2.4,.086,.16,aluminiumRail);
        for(int j=-2;j<=2;j++){
            double z=j*5.34;
            b.box(front*19.48+east*z+up*137.,.23,11.1,.41,grey);
        }
    }

    // The first enclosure carries the dial. Three progressively narrower
    // setbacks above it catch coloured pools from the luminaires below.
    auto tier=[&](double low,double high,double width,double depth,int bays,bool lit){
        auto start=vertices.size();
        double y=(low+high)*.5,h=high-low;
        b.box(up*y,width,h,depth,lit?panel:grey);
        for(int face=0;face<4;face++){
            Vec3 n=ring(.5*pi*face),t=cross(up,n);
            double d=(face%2 ? depth : width)*.5,w=(face%2 ? width : depth)*.5;
            for(int j=0;j<=bays;j++){
                auto p=n*(d+.02)+t*(w*(2.*j/bays-1.));
                b.beam(p+up*low,p+up*high,.107,.128,aluminiumRail);
            }
            for(double v=low+3.48;v<high-.45;v+=3.48)
                b.panel(n*(d+.016)+up*v,t*w,up*.031,iron);
            if(lit){
                for(int j=0;j<3;j++){
                    auto p=n*(d+.33)+t*((j-1)*w*.58)+up*(low+.22);
                    b.beam(p-t*.29,p+t*.29,.28,.27,graphite);
                }
            }
        }
        b.box(up*(high-.092),width+.13,.19,depth+.13,aluminiumRail);
        if(lit)tag(start,0x594f0000u);
    };
    tier(130.,166.6,23.7,31.9,7,false);
    tier(166.6,181.7,19.3,24.,5,true);
    tier(181.7,196.4,13.21,17.45,4,true);
    tier(196.4,215.3,7.44,8.6,3,true);
    for(double y:{166.6,181.7,196.4}){
        double r=y<170?10.:y<190?7.:4.8;
        for(int side:{-1,1}){
            auto p=east*(r*side)+south*(.62*r)+up*(y+1.1);
            b.tube(p-up*1.14,p+up*.61,.12,zinc,6);
            b.tube(p-east*(.40*side),p+east*(.62*side),.86,enamel,12,true);
        }
    }
    Vec3 n=south*(-1.);
    Vec3 face=n*19.45+up*146.4;
    b.box(face-up*.51,18.12,24.5,1.54,{0xa49c9c});
    auto dial=face+n*.79;
    for(int i=-2;i<=2;i++)
        b.box(dial+east*(i*3.57)-up*.49,.085,24.38,.095,aluminiumRail);
    for(int j=-2;j<=2;j++)
        b.box(dial+up*(j*4.7),18.04,.041,.051,band);
    for(int s:{-1,1}){
        auto p=face+east*(s*5.5)+up*12.;
        b.tube(p,p+up*1.8,.064,iron,6);
        b.tube(p+up*1.16,p+up*1.16+n*.23,.67,graphite,12,true);
    }
    const auto clockStart=vertices.size();
    constexpr Paint luminous{0xf8f7ef};
    for(int j=0;j<12;j++){
        // Looking at a north-facing dial from the station, west is right.
        Vec3 v{-std::sin(j*pi/6),std::cos(j*pi/6),0};
        Vec3 p=dial+v*6.72+n*.28;
        if(j%3){
            auto tangent=cross(n,v);
            b.panel(p,tangent*.24,v*.75,luminous);
            b.panel(p-n*.075,tangent*.31,v*.82,stone);
            continue;
        }
        // Raised numerals III, VI, IX and XII.
        auto stroke=[&](double x0,double y0,double x1,double y1){
            b.beam(p+Vec3{x0,y0,0},p+Vec3{x1,y1,0},.18,.16,luminous);
        };
        double width=(j==0?1.35:j==3?.98:1.15);
        for(int s:{-1,1})stroke(-width,.87*s,width,.87*s);
        if(j==0 || j==9){
            double c=j==0?.51:-.44;
            stroke(c-.52,.81,c+.52,-.8);
            stroke(c+.52,.81,c-.52,-.8);
            stroke(j==0?-.38:.65,-.84,j==0?-.38:.65,.84);
            if(!j)stroke(-.99,-.84,-.99,.84);
        }else if(j==3){
            for(double u:{-.67,0.,.67})stroke(u,-.85,u,.85);
        }else{
            stroke(.96,.81,.28,-.84);
            stroke(.28,-.84,-.34,.81);
            stroke(-.82,-.84,-.82,.84);
        }
    }
    clockHands(b,dial+n*.57,n,5.92,luminous.rgb);
    b.tube(dial+n*.21,dial+n*1.17,.43,luminous,16,true);
    tag(clockStart,0x59430000u);

    // The obstruction markings follow the open truss, including the
    // tiny alternating struts visible against a bright sky.
    b.box(up*215.74,5.6,.82,5.6,iron);
    b.tube(up*216.,up*219.,2.32,graphite,12,true);
    for(int j=0;j<10;j++){
        double y=218.+j*2.18;
        double r=1.63-.086*j;
        auto tint=(j/2)%2==0?orange:enamel;
        for(int k=0;k<4;k++){
            auto a=ring(.5*pi*k+.785),c=ring(.5*pi*(k+1)+.785);
            b.beam(up*y+a*r,up*(y+2.18)+a*(r-.086),.24,.24,tint);
            b.beam(up*y+a*r,up*y+c*r,.125,.142,tint);
            b.beam(up*y+a*r,up*(y+2.18)+c*(r-.086),.127,.12,tint);
        }
    }
    b.box(up*239.76,.63,.41,.63,redLight);
}

// A single curtain-wall bay between two successive floor plates. Split
// off the spandrel and the metal return so they stay aligned on twisted
// and sloped walls. The remaining glass gets one room's worth of UVs.
void pane(Builder& b, Vec3 a, Vec3 q, Vec3 c, Vec3 d, Paint glassPaint, Paint spandrel, double fraction = .15,
          Paint mullion = iron) {
    auto left = mix(a, d, fraction), right = mix(q, c, fraction);
    auto p = mix(left, right, .948), r = mix(d, c, .948);
    b.quad(a, q, right, left, spandrel);
    b.quad(left, p, r, d, glassPaint);
    b.quad(p, right, c, r, mullion);
}

void allianz(Builder& b) {
    // Eight six-storey pillows between the external lift banks. The
    // surrounding piazza is seven metres above the foot of the tower.
    constexpr Paint frost{0x809ba5, steel}, porcelain{0xc2c6bc, steel};
    constexpr double half = 30.75, start = 13.2, rise = 3.9;
    b.box({0, 2.4, 0}, 59., 23., 22., slate);
    b.box({0, 7.2, 0}, 70., 1.45, 25., frost);
    b.box({0, 204.6, 0}, 61.5, 9.2, 23.6, frost);
    for (int s : {-1, 1}) {
        auto n = south * double(s), t = cross(up, n);
        auto at = [&](int j, int k) {
            double phase = double(k % 6) / 6.;
            double depth = 11.89 + 3.68 * phase * (1. - phase);
            return n * depth + t * (half * (j / 12. - 1.)) + up * (start + rise * k);
        };
        for (int f = 0; f < 48; ++f) {
            for (int j = 0; j < 24; ++j) {
                pane(b, at(j, f), at(j + 1, f), at(j + 1, f + 1), at(j, f + 1), window(f, j), frost, .135,
                     zinc);
            }
            if (f % 6 == 0) {
                b.beam(at(0, f), at(24, f), .49, .46, porcelain);
                if (f == 12 || f == 30)
                    b.beam(at(0, f) + up * .87, at(24, f) + up * .87, .62, 1.43, zinc);
            }
        }
        for (int j = -11; j <= 11; ++j) {
            auto v = n * 12. + t * (j * 2.56);
            b.beam(v + up * 200., v + up * 209., .21, .54, porcelain);
        }
        b.beam(n * 11.95 + up * 208.7 - t * half, n * 11.95 + up * 208.7 + t * half, .47, .81, whiteSteel);
        b.box({s * 32.67, 96.3, 0}, 5.55, 206., 23.86, porcelain);
        b.box({s * 35.53, 99., 0}, .31, 191., 13.8, slate);
        for (int k = -3; k <= 3; ++k)
            b.box({s * 35.72, 100., k * 2.3}, .29, 192., .23, aluminium);
        for (int k = 0; k <= 16; ++k)
            b.box({s * 35.69, 7.4 + k * 11.7, 0}, .36, .38, 14.1, porcelain);
        b.box({s * 30.14, 205., 0}, 1.5, 7.8, 24., porcelain);
        b.box({s * 29.8, 209., 11.3}, .52, .69, .53, redLight);
        for (int j : {-1, 1}) {
            Vec3 foot{j * 23.8, 5.2, s * 36.5}, head{j * 26.4, 60.5, s * 12.};
            b.box({foot.x, -.3, foot.z}, 5.5, 12.8, 6.4, concrete);
            b.tube(foot, head, .85, gold, 12, true);
            b.tube(foot, mix(foot, head, .061), 1.18, graphite, 12, true);
            b.tube(mix(foot, head, .95), head, 1.18, iron, 12, true);
            b.box(head, 2.86, 3.52, 1.6, graphite);
        }
    }
    for (int i = -3; i <= 3; ++i)
        b.box({i * 7.1, 209.5, 0}, 5.96, 1.73, 13.4, zinc);
    b.tube(up * 209., up * 227., .84, aluminium, 12, true);
    b.tube(up * 227., up * 241.6, .44, whiteSteel, 10, true);
    for (int i = 0; i < 4; ++i) {
        auto v = ring(i * pi / 2., 4.8);
        b.beam(v + up * 210., up * 224., .3, .31, iron);
    }
    b.box(up * 241.7, .7, .6, .7, redLight);
}

void generali(Builder& b) {
    // Strong rotation at the plaza, almost none at the top. The offset
    // between opposite corners gives the plan its rounded rhombus shape.
    constexpr int bays = 56, floors = 44;
    constexpr Paint graphiteBlue{0x466276, steel}, smoked{0x293d52, office};
    auto plate = [](int j, int f) {
        auto p = ring(2 * pi * j / bays);
        double r = 1. / std::pow(std::pow(std::abs(p.x), 3.6) + std::pow(std::abs(p.z), 3.6), 1. / 3.6);
        double h = double(f) / floors, lift = 1. - h;
        double a = -49.6 * rad * (1. - lift * lift);
        auto x = ring(a), z = ring(a - pi * .5);
        double u = 21.35 * p.x + 3.15 * p.z;
        return (x * u + z * (16.35 * p.z)) * (r * (1. + .17 * lift * lift)) + up * (7. + 170. * h);
    };
    b.tube(up * (-7.), up * 12., 16., slate, 28, true);
    for (int j = 0; j < bays; ++j) {
        auto a = plate(j, 0), q = plate(j + 1, 0);
        b.triangle(up * 7., q, a, graphite);
        b.triangle(up * 177., plate(j, floors), plate(j + 1, floors), iron);
        if (j % 3 == 0)
            b.tube(a * .75 - up * 9., a * .87 + up * 1.1, .39, zinc, 8, true);
        for (int f = 0; f < floors; ++f) {
            auto p = plate(j, f), v = plate(j + 1, f), c = plate(j + 1, f + 1), d = plate(j, f + 1);
            pane(b, p, v, c, d, window(f, j, smoked), graphiteBlue, .17, iron);
            if (j % 28 == 4 || j % 28 == 18)
                b.beam(p, d, .76, .81, aluminium);
            if (f == floors - 1)
                b.beam(c, d, .53, .57, aluminium);
            if (f == 1 || f == 21 || f == 41)
                b.beam(p, v, .35, .44, graphite);
        }
    }
    b.tube(up * 176., up * 178.6, 11.5, iron, 20, true);
    for (int i = 0; i < 6; ++i) {
        auto p = ring(i * pi / 3., 7.5);
        b.box(p + up * 178.85, 4.67, 1.47, 3.7, zinc);
    }
    for (int j : {4, 32})
        b.box(plate(j, floors) + up * .5, .61, .67, .61, redLight);
}

void libeskind(Builder& b) {
    // The broad face follows a shallow vertical arc. Eight narrowing
    // levels of steel and glass draw the crown up to the southeast point.
    constexpr int floors = 29, ribs = 8;
    constexpr Paint neutral{0x637888, glass}, reveal{0x3f5361, steel};
    auto at = [](double u, double v, int f) {
        double y = f <= floors ? 6. + 129. * f / floors : 135. + 5. * (f - floors);
        double h = (y - 6.) / 169., top = std::max((y - 135.) / 40., 0.);
        double taper = .969 * std::pow(top, 1.55);
        double x = u * (24.2 - 2.3 * v) - .7 * (v + 1.);
        double z = v * 14.4 + u * u * (2.45 - 2.45 * v);
        return Vec3{std::lerp(x, 21., taper), y, std::lerp(z, 13.9, taper) - 46. * h * (1. - h)};
    };
    b.box(up * .25, 37., 14.5, 21., slate);
    for (int side = 0; side < 4; ++side) {
        auto n = ring(side * pi * .5), t = cross(up, n);
        int count = side % 2 ? 22 : 11;
        auto point = [&](int j, int f) {
            auto p = n + t * (2. * j / count - 1.);
            return at(p.x, p.z, f);
        };
        for (int j = 0; j < count; ++j) {
            b.triangle(at(0, 0, 0), point(j + 1, 0), point(j, 0), graphite);
            b.triangle(at(0, 0, floors + ribs), point(j, floors + ribs), point(j + 1, floors + ribs), iron);
            for (int f = 0; f < floors + ribs; ++f) {
                auto a = point(j, f), q = point(j + 1, f), c = point(j + 1, f + 1), d = point(j, f + 1);
                Paint face = f >= floors ? neutral : window(f, j);
                pane(b, a, q, c, d, face, reveal, side == 3 ? .17 : .105);
                if (f >= floors) {
                    b.beam(a, q, .5, .52, graphite);
                    if (j % 3 == 0)
                        b.beam(a, d, .31, .31, zinc);
                } else if (j == 0)
                    b.beam(a, d, .52, .62, aluminium);
            }
        }
    }
    b.box(at(0, 0, floors + ribs), .56, .62, .55, redLight);
}

constexpr Paint cobalt{0x29628d, glass}, marine{0x335673, steel};
void spire(Builder& b, Vec3 nose) {
    // Rounded end bay below the stainless steel scroll. The open seam
    // winds around an exposed central mast as the shell narrows.
    auto at = [&](double y) { return nose + up * y; };
    b.tube(at(.15), at(152.), 5.26, cobalt, 32, true);
    for (int f = 0; f < 32; ++f) {
        double y = 6. + 140. * f / 31.;
        b.tube(at(y), at(y + .65), 5.39, marine, 28, true);
    }
    b.tube(at(151.2), at(201.), .94, iron, 12, true);
    b.tube(at(200.), at(229.6), .44, aluminium, 10, true);
    constexpr int count = 17, steps = 20;
    auto profile = [&](int j, int i, double offset) {
        double t = double(i) / steps;
        double radius = 4.39 - 3.77 * t + offset;
        return at(152. + 74. * t) + ring(4.48 * t + 5.38 * j / count, radius);
    };
    for (int i = 0; i < steps; ++i) {
        auto edge = [&](int j, int k) { return profile(j, k, 0); };
        auto inner = [&](int j, int k) { return profile(j, k, -.22); };
        for (int j = 0; j < count; ++j) {
            auto a = edge(j, i), q = edge(j + 1, i), c = edge(j + 1, i + 1), d = edge(j, i + 1);
            b.quad(a, q, c, d, (j % 5 == 0) ? whiteSteel : aluminium);
            b.quad(inner(j + 1, i), inner(j, i), inner(j, i + 1), inner(j + 1, i + 1), iron);
            if (i == 0)
                b.quad(q, a, inner(j, i), inner(j + 1, i), iron);
            if (i == steps - 1)
                b.quad(d, c, inner(j + 1, i + 1), inner(j, i + 1), aluminium);
        }
        b.quad(edge(0, i), edge(0, i + 1), inner(0, i + 1), inner(0, i), whiteSteel);
        b.quad(edge(count, i + 1), edge(count, i), inner(count, i), inner(count, i + 1), whiteSteel);
        b.beam(edge(0, i), edge(0, i + 1), .26, .28, whiteSteel);
        if (i % 4 == 0)
            b.beam(at(152. + 74. * i / steps), inner(count / 2, i), .18, .24, iron);
    }
    b.box(at(229.72), .59, .56, .59, redLight);
}

void garibaldi(Builder& b, double centre, double spread, double height, int floors) {
    // Three separate tangent frames, all measured from the centre of the
    // Piazza Gae Aulenti. Each arc has a concave and a convex curtain wall.
    constexpr int count = 32;
    auto at = [&](int j, double r, double y) {
        double angle = spread * rad * (2. * j / count - 1.);
        return Vec3{r * std::sin(angle), y, centre - r * std::cos(angle)};
    };
    bool tower = floors == 31;
    double roof = height - (tower ? 6. : 3.);
    auto level = [&](int i) { return 6. + i * (roof - 6.) / floors; };
    for (int j = 0; j < count; ++j) {
        auto inner = at(j, 54., 0.), next = at(j + 1, 54., 0.);
        auto outer = at(j, 72., 0.), far = at(j + 1, 72., 0.);
        auto edge = [&](Vec3 a, Vec3 q) {
            b.quad(a - up * 7., q - up * 7., q + up * 6., a + up * 6., graphite);
            for (int f = 0; f < floors; ++f) {
                double y = level(f), v = level(f + 1);
                Paint colour = window(f, j, cobalt);
                pane(b, a + up * y, q + up * y, q + up * v, a + up * v, colour, marine, .132, iron);
            }
            b.quad(a + up * roof, q + up * roof, q + up * height, a + up * height, cobalt);
            b.quad(q + up * roof, a + up * roof, a + up * height, q + up * height, iron);
            b.beam(a + up * height, q + up * height, .33, .42, aluminium);
        };
        edge(inner, next);
        edge(far, outer);
        b.quad(inner + up * roof, next + up * roof, far + up * roof, outer + up * roof, zinc);
        if (j % 3 == 1) {
            auto p = at(j, 62.4, roof + .82), q = at(j + 2, 62.4, roof + .82);
            b.beam(p, q, 5.4, 1.82, iron);
            b.beam(p + up * .93, q + up * .93, 4.7, .14, aluminium);
        }
        // Raised arcade, glass canopy and the repeated radial struts.
        auto a = at(j, 42., 0.), q = at(j + 1, 42., 0.);
        b.quad(a - up * 7., q - up * 7., q + up * 6., a + up * 6., {0x776d60, facade});
        b.quad(a + up * 6., q + up * 6., next + up * 6., inner + up * 6., concrete);
        b.quad(a + up * 11.7, q + up * 11.7, next + up * 12.4, inner + up * 12.4, slate);
        b.quad(q + up * 11.7, a + up * 11.7, inner + up * 12.4, next + up * 12.4, iron);
        b.beam(a + up * 11.7, q + up * 11.7, .46, .84, aluminium);
        b.beam(a + up * 11.7, inner + up * 12.4, .26, .33, whiteSteel);
        if (j % 4 == 0) {
            b.beam(a + up * 6., a + up * 11.6, .38, .48, zinc);
            b.beam(a + up * 8., at(j, 45.9, 12.), .31, .34, whiteSteel);
        }
    }
    for (int i : {0, count}) {
        auto a = at(i, i ? 54. : 72., 0.), q = at(i, i ? 72. : 54., 0.);
        b.quad(a - up * 7., q - up * 7., q + up * height, a + up * height, marine);
        for (int j = 0; j < 6; ++j) {
            auto p = mix(a, q, j / 6.), v = mix(a, q, (j + 1) / 6.);
            Vec3 n = unit(cross(q - a, up)) * .12;
            b.quad(p + n + up * 6., v + n + up * 6., v + n + up * roof, p + n + up * roof, slate);
            b.beam(p + n + up * 6., p + n + up * height, .19, .35, aluminium);
        }
        auto p = at(i, 42., 0.), v = at(i, 54., 0.);
        if (i == 0)
            std::swap(p, v);
        b.quad(p - up * 7., v - up * 7., v + up * 6., p + up * 6., granite);
        b.box(q + up * height, .56, .7, .56, redLight);
    }
    if (tower)
        spire(b, at(count, 55.4, 0.));
}

void uniCreditA(Builder& b) {
    garibaldi(b, 60., 32., 152., 31);
}
void uniCreditB(Builder& b) {
    garibaldi(b, 59.3, 31.4, 100., 21);
}
void uniCreditC(Builder& b) {
    garibaldi(b, 58.4, 38., 50., 11);
}

// Seeded per building. The crown has an irregular rim and a smaller,
// offset upper whorl. Darker undersides separate overlapping foliage.
struct Garden {
    Builder& b;
    uint32_t state;
    double sample() {
        state = state * 1664525u + 1013904223u;
        return (state >> 8) * (1. / 16777216.);
    }
    void crown(Vec3 centre, double radius, double h, bool shrub) {
        constexpr Paint leaf[]{{0x69833f}, {0x537449}, {0x91a444}, {0x465c36}, {0xb6a34e},
                               {0x537234}, {0x889350}, {0x405e43}, {0x637d40}, {0x748c42}};
        auto hue = leaf[int(sample() * std::size(leaf))];
        Paint shade{(hue.rgb >> 1) & 0x7f7f7f};
        Vec3 tip = centre + up * h + ring(2 * pi * sample(), .23 * radius);
        Vec3 bottom = centre - up * (.82 * h);
        constexpr int count = 6;
        Vec3 low[count], high[count];
        double phase = sample() * 2 * pi;
        for (int i = 0; i < count; ++i) {
            double a = phase + i * 2 * pi / count;
            low[i] = centre + ring(a, radius * (.69 + .43 * sample())) + up * ((sample() * .41 - .25) * h);
            if (!shrub)
                high[i] = centre + ring(a + .21, radius * (.45 + .36 * sample())) +
                          up * ((.37 + .24 * sample()) * h);
        }
        for (int j = 0; j < count; ++j) {
            int q = (j + 1) % count;
            b.triangle(bottom, low[q], low[j], shade);
            if (shrub)
                b.triangle(tip, low[j], low[q], hue);
            else {
                b.triangle(low[j], low[q], high[j], hue);
                b.triangle(high[j], low[q], high[q], hue);
                b.triangle(tip, high[j], high[q], hue);
            }
        }
    }
    void tree(Vec3 p, Vec3 n, double h) {
        Vec3 centre = p + n * (.58 + h * .15) + up * (.61 * h);
        b.tube(p, centre, .09, {0x62543b}, 4);
        crown(centre, .79 + .23 * h, h * .47, false);
        crown(mix(p, centre, .73) + ring(sample() * 2 * pi, h * .17), h * .23, h * .22, true);
    }
};

void forest(Builder& b, double width, double depth, double height, int floors) {
    constexpr Paint lava{0x464548}, stoneware{0xe7e3db}, charcoal{0x444640, steel};
    Garden plants{b, 8341u + unsigned(floors) * 519u};
    double plate = height - 4.6, rise = (plate - 5.) / floors;
    b.box(up * ((plate - 7.) * .5), width, plate + 7., depth, lava);
    b.box(up * 3., width + 1.2, 2., depth + 1.2, granite);
    b.box(up * plate, width + .8, .53, depth + .8, stoneware);
    b.box(up * (height - 2.4), width * .59, 4.8, depth * .58, graphite);
    b.box(up * (height - .24), width * .62, .48, depth * .62, zinc);
    for (int side = 0; side < 4; ++side) {
        auto n = ring(side * pi * .5), t = cross(up, n);
        double r = (side % 2 ? depth : width) * .5, w = side % 2 ? width : depth;
        int slots = w > 28 ? 5 : w > 22 ? 4 : 3;
        double span = w / slots;
        for (int f = 0; f < floors; ++f) {
            double y = 5. + rise * f;
            auto centre = up * y + n * r;
            auto opening = [&](int i) { return (i + side * 2 + i / 5) % slots; };
            for (int j = 0; j < slots; ++j) {
                auto p = centre + t * ((j + .5) * span - w * .5);
                for (int s : {-1, 1}) {
                    auto q = p + t * (s * span * .247);
                    b.panel(q + up * (rise * .43) + n * .05, t * (span * .17), up * (rise * .358),
                            window(f + side, j * 2 + s + 3));
                    b.panel(q + up * (rise * .08) + n * .08, t * (span * .178), up * .11, granite);
                }
                if (j == opening(f))
                    continue;
                double length = span - .14;
                auto beam = [&](double out, double v, double depth, double h, Paint paint) {
                    auto a = p + n * out + up * v;
                    b.beam(a - t * (length * .5), a + t * (length * .5), depth, h, paint);
                };
                beam(1.48, 0., 3.13, .34, stoneware);
                beam(2.43, .52, 1.13, .84, charcoal);
                beam(2.46, .95, .98, .08, shadow);
                beam(3.01, .31, .14, .38, stoneware);
                beam(3.02, 1.18, .08, .09, iron);
                for (int s : {-1, 1}) {
                    auto edge = p + t * (s * length * .49) + n * 3.;
                    b.beam(edge, edge + up * 1.2, .075, .075, zinc);
                    auto root = p + t * ((s * .24 + plants.sample() * .08) * length) + up * .95 + n * 2.53;
                    // Alternate single and double plantings. Tall trees
                    // take the openings left by the next floor.
                    bool tall = (f + 1 == floors || opening(f + 1) == j) && s == 1;
                    if (s == 1 || (f + j + side) % 6 >= 3)
                        plants.tree(root, n, (tall ? 4.83 : 1.72) + plants.sample() * (tall ? 2.52 : 1.92));
                    auto shrub = root + n * .48 - t * (s * .74);
                    plants.crown(shrub + up * .35, 1.11, .62, true);
                    plants.crown(shrub + t * (s * 1.4) - up * .05, .81, .73, true);
                }
            }
        }
        for (int j = -1; j <= 1; ++j) {
            auto v = n * (r - 1.) + t * (j * w * .32) + up * (plate + .54);
            b.box(v, 1.82, .84, 1.82, charcoal);
            plants.tree(v, n, 3.25 + plants.sample() * 1.31);
        }
    }
}

void boscoSouth(Builder& b) {
    forest(b, 32.6, 19.5, 110., 27);
}
void boscoNorth(Builder& b) {
    forest(b, 19., 25., 76., 19);
}
constexpr Sight sites[]{
    {"Tokyo Tower", "Tokyo", {35.658590, 139.745445, 333}, 51, 51, 34, 0, tokyoTower},
    {"Tokyo Metropolitan Government Building",
     "Tokyo",
     {35.689498, 139.691711, 243.4},
     25,
     56,
     -11,
     35,
     cityHall},
    {"Mode Gakuen Cocoon Tower", "Tokyo", {35.691594, 139.696941, 203.65}, 40, 29, -3, 10, cocoon},
    {"NTT Docomo Yoyogi Building", "Tokyo", {35.684394, 139.703120, 240}, 20, 24, -11.7, 35, yoyogi},
    {"Allianz Tower", "Milan", {45.477620, 9.157327, 242}, 37, 13, -42.9, 30, allianz},
    {"Generali Tower", "Milan", {45.477867, 9.155179, 177}, 27, 27, 14, 30, generali},
    {"PwC Tower", "Milan", {45.478836, 9.156671, 175}, 28, 16, 21.6, 30, libeskind},
    {"UniCredit Tower", "Milan", {45.483891, 9.189929, 230}, 41, 22, 46.6, 6, uniCreditA},
    {"UniCredit Tower B", "Milan", {45.484001, 9.189040, 100}, 40, 22, -25.7, 6, uniCreditB},
    {"UniCredit Tower C", "Milan", {45.483181, 9.188798, 50}, 46, 22, -130.2, 6, uniCreditC},
    {"Bosco Verticale South", "Milan", {45.485703, 9.190536, 110}, 18, 12, -9, 35, boscoSouth},
    {"Bosco Verticale North", "Milan", {45.486000, 9.189984, 76}, 11, 14, -9, 35, boscoNorth},
};
} // namespace

std::span<const Sight> pacificLandmarks() {
    return sites;
}
} // namespace frog
