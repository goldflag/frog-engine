#include "landmarks.hpp"
#include "world.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace frog {
namespace {
constexpr double pi = 180 * rad;
constexpr Vec3 up{0, 1, 0};
constexpr Geo pyramid{37.7951663, -122.4027858, 5.3}, salesforce{37.7897756, -122.3969271, 5.0},
    coit{37.8023742, -122.4058338, 91}, ferry{37.7954426, -122.3936041, 3.3},
    sutro{37.7552413, -122.4528527, 255};
constexpr Geo fremont{37.789765, -122.395333, 4.2}, transit{37.789101, -122.396888, 5.6};
constexpr Geo palace{37.802919, -122.448400, 2.9};
constexpr Geo southGate{37.8140137, -122.477891}, northGate{37.8255024, -122.4792339},
    westBay{37.7907535, -122.3858232}, eastBay{37.805622, -122.3698996}, centerPier{37.79819, -122.3778603},
    eastTower{37.8152654, -122.3585055};

enum Finish : uint32_t { matte, glass, steel, asphalt, facade, lamp, beacon, office = 8, litOffice };
struct Paint {
    uint32_t rgb;
    Finish finish = matte;
};
constexpr Paint vermilion{0xc7432c, steel}, rust{0x952e21, steel}, scarlet{0xe35a39, steel},
    zinc{0xb7bfc1, steel}, iron{0x6f7c86, steel}, whiteSteel{0xe0e1da, steel}, pier{0xa59b8b},
    pierEdge{0xcac0ad}, road{0x565659, asphalt}, lampLight{0xffdaa4, lamp}, redLight{0xff2713, beacon};

Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Vec3 ring(double angle, double r = 1) {
    return {r * std::cos(angle), 0, -r * std::sin(angle)};
}

// Build in a feature's local frame and transform to chart coordinates once, at emission.
// The local +z axis runs along the length of a crossing. The upper rim of every loft
// winds counterclockwise looking down, so all solids also work with back-face culling.
struct Builder {
    std::vector<Landmark> meshes;
    std::string_view name;
    Vec3 origin{}, xAxis{1, 0, 0}, zAxis{0, 0, 1};

    void orient(Vec3 p, Vec3 along) {
        origin = p;
        zAxis = unit({along.x, 0, along.z});
        xAxis = {zAxis.z, 0, -zAxis.x};
    }
    void start() { meshes.emplace_back().name = name; }
    void building(Geo at, double angle = 0) {
        orient(bayChart(at), {-std::sin(angle * rad), 0, std::cos(angle * rad)});
        start();
    }
    Vec3 rotate(Vec3 a) const { return xAxis * a.x + up * a.y + zAxis * a.z; }
    void vertex(Vec3 p, Vec3 n, double u, double v, Paint paint) {
        p = origin + rotate(p);
        n = rotate(n);
        meshes.back().vertices.push_back({float(p.x), float(p.y), float(p.z), float(n.x), float(n.y),
                                          float(n.z), float(u), float(v), paint.rgb, paint.finish});
    }
    void triangle(Vec3 a, Vec3 b, Vec3 c, Paint paint) {
        auto n = unit(cross(b - a, c - a));
        auto& mesh = meshes.back();
        uint32_t k = uint32_t(mesh.vertices.size());
        vertex(a, n, 0, 0, paint);
        vertex(b, n, length(b - a), 0, paint);
        vertex(c, n, .5 * length(b - a), length(c - a), paint);
        mesh.indices.insert(mesh.indices.end(), {k, k + 1, k + 2});
    }
    void quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Paint paint) {
        const Vec3 n = unit(cross(b - a, d - a));
        const double w = length(b - a), h = length(d - a);
        auto& mesh = meshes.back();
        auto base = uint32_t(mesh.vertices.size());
        // Architectural panes carry unit UVs. The integer part of U selects
        // a reproducible room from the pane's local bottom corner.
        bool pane = paint.finish == office || paint.finish == litOffice;
        double u = pane ? double(uint32_t(std::abs(a.x * 67.35 + a.y * 435.57 + a.z * 13.73)) % 4096) : 0.;
        double right = u + (pane ? 1. : w), top = pane ? 1. : h;
        vertex(a, n, u, 0, paint);
        vertex(b, n, right, 0, paint);
        vertex(c, n, right, top, paint);
        vertex(d, n, u, top, paint);
        mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
    // Rectangle centred at p with half axes u, v.
    void panel(Vec3 p, Vec3 u, Vec3 v, Paint paint) {
        quad(p - u - v, p + u - v, p + u + v, p - u + v, paint);
    }
    void taper(Vec3 a, Vec3 b, double width, double depth, double topWidth, double topDepth, Paint paint) {
        Vec3 u{width / 2, 0, 0}, v{0, 0, depth / 2}, s{topWidth / 2, 0, 0}, t{0, 0, topDepth / 2};
        quad(a - u - v, a - u + v, b - s + t, b - s - t, paint);
        quad(a - u + v, a + u + v, b + s + t, b - s + t, paint);
        quad(a + u + v, a + u - v, b + s - t, b + s + t, paint);
        quad(a + u - v, a - u - v, b - s - t, b + s - t, paint);
        panel(b, t, s, paint);
        panel(a, u, v, paint);
    }
    void box(Vec3 p, double w, double h, double d, Paint paint) {
        if (paint.finish == lamp || paint.finish == beacon)
            meshes.back().lights.push_back({origin + rotate(p), paint.finish == beacon});
        taper(p - up * (h / 2), p + up * (h / 2), w, d, w, d, paint);
    }
    // A square-ended beam. Width runs horizontally across its axis, height normal to that.
    void beam(Vec3 a, Vec3 b, double width, double height, Paint paint) {
        const Vec3 axis = unit(b - a);
        const Vec3 right = std::abs(axis.y) > .99999 ? Vec3{1, 0, 0} : unit(cross(up, axis));
        const Vec3 u = right * (width * .5), v = unit(cross(axis, right)) * (height * .5);
        quad(a - u - v, a + u - v, b + u - v, b - u - v, paint);
        quad(a + u - v, a + u + v, b + u + v, b + u - v, paint);
        quad(a + u + v, a - u + v, b - u + v, b + u + v, paint);
        quad(a - u + v, a - u - v, b - u - v, b - u + v, paint);
        panel(a, v, u, paint);
        panel(b, u, v, paint);
    }
    // Ring strip, including a shared pair at the seam. Used for cables, columns and dials.
    void tube(Vec3 a, Vec3 b, double radius, Paint paint, int sides = 8, bool caps = false) {
        auto& mesh = meshes.back();
        auto base = uint32_t(mesh.vertices.size());
        Vec3 axis = unit(b - a), u = unit(cross(std::abs(axis.y) > .99 ? Vec3{1, 0, 0} : up, axis)),
             v = cross(axis, u);
        const double dist = length(b - a);
        for (int i = 0; i <= sides; ++i) {
            double angle = 2 * pi * i / sides;
            Vec3 n = u * std::cos(angle) + v * std::sin(angle);
            vertex(a + n * radius, n, angle * radius, 0, paint);
            vertex(b + n * radius, n, angle * radius, dist, paint);
            if (i == 0)
                continue;
            uint32_t j = base + 2 * (i - 1);
            mesh.indices.insert(mesh.indices.end(), {j, j + 2, j + 3, j, j + 3, j + 1});
        }
        if (!caps)
            return;
        for (int end = 0; end < 2; end++) {
            auto k = uint32_t(mesh.vertices.size());
            for (int i = 0; i < sides; ++i) {
                double angle = (end ? 2 : -2) * pi * i / sides;
                auto offset = (u * std::cos(angle) + v * std::sin(angle)) * radius;
                vertex((end ? b : a) + offset, end ? axis : axis * (-1), radius * std::cos(angle),
                       radius * std::sin(angle), paint);
                if (i >= 2)
                    mesh.indices.insert(mesh.indices.end(), {k, k + i - 1, k + i});
            }
        }
    }
};
// A deck sample carries its horizontal normal so curved approaches share their
// vertices across station boundaries. Paint stripes sit on this same graded surface.
struct Section {
    Vec3 middle, right;
    Vec3 point(double offset, double height = 0) const { return middle + right * offset + up * height; }
};
void carriageway(Builder& b, Section a, Section d, double width, double farWidth, int lanes, int direction) {
    if (dot(a.right, cross(up, d.middle - a.middle)) < 0) {
        std::swap(a, d);
        std::swap(width, farWidth);
    }
    auto stripe = [&](double x, double w, double begin, double end, Paint p) {
        Vec3 l = a.point(x - w / 2, .026), r = a.point(x + w / 2, .026);
        double x1 = x * (farWidth - .9) / (width - .9);
        Vec3 u = d.point(x1 - w / 2, .026) - l, v = d.point(x1 + w / 2, .026) - r;
        b.quad(r + v * begin, l + u * begin, l + u * end, r + v * end, p);
    };
    // A cuboid centred on each chord would leave triangular holes where the
    // route bends. Use the same cross section for both adjoining panels.
    auto l = a.point(-width * .5), r = a.point(width * .5), p = d.point(-farWidth * .5),
         q = d.point(farWidth * .5);
    auto down = up * .96;
    b.quad(r, l, p, q, road);
    b.meshes.back().panels.push_back({b.origin + b.rotate(r), b.origin + b.rotate(l), b.origin + b.rotate(p),
                                      b.origin + b.rotate(q), lanes, direction});
    b.quad(l - down, r - down, q - down, p - down, road);
    b.quad(l, l - down, p - down, p, road);
    b.quad(r, q, q - down, r - down, road);
    const double half = width / 2 - .45;
    for (int i = 0; i <= lanes; ++i) {
        double x = 2 * half * i / lanes - half;
        if (i == 0 || i == lanes)
            stripe(x, .18, 0, 1, {0xe6e3d7});
        else if (direction == 0 && i == lanes / 2) {
            b.beam(a.point(0, .34), d.point(0, .34), .32, .68, pierEdge);
            for (int s : {-1, 1})
                stripe(s * .34, .14, 0, 1, {0xe2a645});
        } else {
            stripe(x, .16, .28, .69, {0xe8e6da});
        }
    }
}
void lightPole(Builder& b, Section at, double side, Paint color) {
    const double inward = side > 0 ? -1 : 1;
    auto tip = at.point(side, 8.6), end = at.point(side + 2.65 * inward, 9.2);
    b.beam(at.point(side), tip, .21, .21, color);
    b.beam(tip, end, .19, .19, color);
    b.box(end, .96, .24, .42, lampLight);
}

// Golden Gate uses one deck, the western Bay Bridge two. Each panel is one
// interval between pairs of suspenders, with the load-bearing truss below.
void suspendedDeck(Builder& b, Section a, Section d, bool gate, int i) {
    const Paint frame = gate ? vermilion : iron, edge = gate ? scarlet : zinc;
    const double side = gate ? 13.55 : 10.65, depth = gate ? 8.65 : 8.3;
    double width = gate ? 19.6 : 20.2;
    carriageway(b, a, d, width, width, gate ? 6 : 5, gate ? 0 : -1);
    if (!gate)
        b.beam(a.point(0, -7.95), d.point(0, -7.95), 20, 1.15, road);
    b.beam(a.point(-side, -1.16), a.point(side, -1.16), .49, .7, frame);
    b.beam(a.point(-side, -depth), a.point(side, -depth), .43, .49, frame);
    for (int s : {-1, 1}) {
        double x = side * s;
        auto top = a.point(x, -.93), bottom = a.point(x, -depth), toe = d.point(x, -depth);
        auto mid = (top + d.point(x, -.93)) * .5;
        b.beam(top, d.point(x, -.93), .58, 1.02, frame);
        b.beam(bottom, toe, .58, .63, frame);
        b.beam(bottom, top, .44, .44, frame);
        b.beam(bottom, mid, .41, .42, frame);
        b.beam(mid, toe, .41, .42, frame);
        b.beam(bottom, d.point(-x, -depth), .27, .29, frame);
        if (gate) {
            b.beam(a.point(11.65 * s, -.17), d.point(11.65 * s, -.17), 3.88, .64, pier);
            b.beam(a.point(9.97 * s, .49), d.point(9.97 * s, .49), .41, .84, frame);
        }
        // Balustrades, with solid curb and open uprights.
        double rail = x - .22 * s;
        b.beam(a.point(rail, .21), d.point(rail, .21), .43, .64, frame);
        b.beam(a.point(rail, 1.32), d.point(rail, 1.32), .17, .18, edge);
        for (int j = 0; j < 4; ++j) {
            Vec3 p = a.point(rail, .91) * (1 - j * .25) + d.point(rail, .91) * (j * .25);
            b.box(p, .14, 1, .15, frame);
        }
        if (i % 4 == 2)
            lightPole(b, a, (gate ? 10.15 : 10.1) * s, frame);
    }
}

// Parabolic suspension profile under a uniformly distributed deck load.
// The far side of a tower continues to the anchor on a shorter, shallower sag.
void suspension(Builder& b, double first, double last, int count, double h0, double h1, double sag, bool gate,
                auto section) {
    auto cable = [=](double t) { return std::lerp(h0, h1, t) - 4 * sag * t * (1 - t); };
    double x = gate ? 13.68 : 10.74;
    for (int i = 0; i < count; ++i) {
        if (i % 12 == 0)
            b.start();
        double t = double(i) / count, u = double(i + 1) / count;
        auto a = section(std::lerp(first, last, t)), d = section(std::lerp(first, last, u));
        suspendedDeck(b, a, d, gate, i);
        for (int s : {-1, 1}) {
            Vec3 from = a.point(x * s, cable(t) - a.middle.y);
            Vec3 to = d.point(x * s, cable(u) - d.middle.y);
            auto paint = gate ? vermilion : zinc;
            auto axis = unit(to - from);
            double r = gate ? .47 : .39;
            b.tube(from - axis * .16, to + axis * .16, r, paint);
            if (i > 0 && from.y > a.middle.y + .5) {
                b.tube(from - axis * .35, from + axis * .35, r + .13, gate ? rust : iron);
                b.tube(a.point(s * x, -.86), from, .135, paint, 5);
                if (!gate || i % 2 == 0)
                    b.box(from + up * (r + .2), .45, .38, .45, lampLight);
            }
        }
    }
}

void goldenTower(Builder& b, double z, bool south) {
    b.start();
    if (south) {
        // Oval concrete fender and flanking navigation lights at the south pier.
        auto outer = [&](int i) {
            double angle = 2 * pi * i / 36;
            return Vec3{36 * std::cos(angle), 0, z - 22 * std::sin(angle)};
        };
        for (int i = 0; i < 36; i++) {
            Vec3 a = outer(i), d = outer(i + 1);
            b.quad(a - up, d - up, d + up * 4.1, a + up * 4.1, pier);
            b.beam(a + up * 4.3, d + up * 4.3, 1.4, .54, pierEdge);
            b.beam(a + up * 3.65, d + up * 3.65, .61, 1.35, pier);
        }
        for (int s : {-1, 1}) {
            b.box({s * 36., 5.4, z}, 1.85, 2.35, 1.85, pier);
            b.box({s * 36., 6.8, z}, .9, .66, .9, redLight);
        }
    }
    b.taper({0, -4, z}, {0, 12.6, z}, 49, 26, 43.5, 20.8, pier);
    b.box({0, 12.5, z}, 44, 1.7, 21.8, pierEdge);
    // Recesses at the corners of each lift create the changing silhouette of
    // the stepped Art Deco shafts. The portal under the first lintel stays open.
    constexpr double stage[][3] = {{13, 10, 16.4},   {24, 9.1, 15.5}, {74, 8.4, 14.2}, {121, 7.65, 12.8},
                                   {161, 6.6, 10.7}, {193, 5.5, 8.9}, {224, 4.6, 7.8}};
    for (int s : {-1, 1}) {
        const double x = s * 13.68;
        for (int i = 0; i < 6; ++i) {
            auto [y, w, d] = stage[i];
            auto [top, wt, dt] = stage[i + 1];
            b.taper({x, y, z}, {x, top, z}, w - .7, d, wt - .7, dt, vermilion);
            b.taper({x, y, z}, {x, top, z}, w, d - 2.9, wt, dt - 2.9, vermilion);
            for (int dir : {-1, 1}) {
                // Narrow vertical shadow joints down the stepped reveals.
                for (int side : {-1, 1}) {
                    auto rib = [&](double y0, double w0, double d0) {
                        return Vec3{x + side * (w0 * .5 - .61), y0, z + dir * (d0 * .5 - .12)};
                    };
                    b.beam(rib(y, w, d), rib(top, wt, dt), .37, .55, scarlet);
                }
                b.beam({x + dir * w * .5, y, z}, {x + dir * wt * .5, top, z}, .74, .43, scarlet);
            }
        }
        b.box({x, 224.2, z}, 5.25, 2.2, 9.1, rust);
        b.tube({x - 2.3, 225, z}, {x + 2.3, 225, z}, 2.28, vermilion, 16, true);
        b.box({x, 227.5, z}, 1.2, .62, 1.2, redLight);
        // The collar extends under the outer wheel track. Its top must
        // clear the deck even at the downhill edge of the tower.
        b.box({x, 73.65, z}, 10.6, 2.2, 18.2, rust);
        for (int dir : {-1, 1})
            b.box({x, 74.96, z + dir * 8.3}, 4.1, 1, 1.6, scarlet);
    }
    for (auto item : std::array<std::array<double, 3>, 6>{{{23.7, 3.2, 5.2},
                                                           {48.5, 3.7, 5.2},
                                                           {115.3, 9.1, 5.1},
                                                           {155, 9.1, 5.1},
                                                           {188.4, 6.7, 4.9},
                                                           {218.7, 6.8, 4.8}}}) {
        auto [y, h, d] = item;
        b.box({0, y, z}, 25, h, d, vermilion);
        for (int s : {-1, 1}) {
            b.box({0, y + s * (h * .5 - .34), z}, 25, .74, d + .68, s > 0 ? scarlet : rust);
            for (int j = -3; j <= 3; j++)
                b.box({j * 2.57, y, z + s * (d * .5 + .04)}, .135, h - .4, .12, rust);
        }
    }
}

void goldenGate(Builder& b) {
    const Vec3 north = bayChart(northGate), south = bayChart(southGate);
    b.orient((south + north) * .5, south - north);
    const double tower = length(south - north) * .5, end = tower + 343;
    auto section = [&](double z) {
        double p = z / tower;
        double dy = 2.65 * p * p;
        return Section{{0, 77.65 - dy, z}, {1, 0, 0}};
    };
    for (int s : {-1, 1})
        goldenTower(b, tower * s, s > 0);
    suspension(b, -tower, tower, 84, 225, 225, 143.25, true, section);
    suspension(b, -end, -tower, 22, 67, 225, 10.4, true, section);
    suspension(b, tower, end, 22, 225, 67, 10.4, true, section);
    for (int s : {-1, 1}) {
        b.start();
        const double z = s * end;
        // Stepped concrete transition pylons and anchor blocks.
        b.taper({0, 0, z + 54 * s}, {0, 64, z + 54 * s}, 49, 111, 39, 98, pier);
        for (int side : {-1, 1}) {
            for (double k : {3., 103.}) {
                auto p = Vec3{15.7 * side, 70, z + s * k};
                b.box(p, 5.4, 34, 8.5, pierEdge);
                b.box(p + up * 17.8, 4.5, 2.2, 7.7, pier);
                b.box(p + up * 19.34, 3.5, 1.5, 5.1, pierEdge);
            }
        }
        auto approach = [&](double distance) {
            const double l = std::max(0., distance - (s == 1 ? 140. : 220.));
            double q = l / (s == 1 ? 620. : 665.);
            return Section{
                {s * q * l, section(z).middle.y + (s == 1 ? -.048 : .006) * distance, z + s * distance},
                unit({1, 0, -2 * q})};
        };
        int steps = s == 1 ? 24 : 30;
        for (int i = 0; i < steps; ++i) {
            if (i % 12 == 0)
                b.start();
            auto a = approach(i * 15.), d = approach((i + 1) * 15.);
            suspendedDeck(b, a, d, true, i);
            if (i >= (s == 1 ? 14 : 9) && i % 3 == 0) {
                for (int side : {-1, 1})
                    b.beam(a.point(side * 10, -8.65), a.point(side * 10, -a.middle.y), 2.4, 2.4, vermilion);
            }
        }
    }
    // Steel arch over Fort Point. Its crown just meets the approach truss.
    b.start();
    for (int side : {-1, 1}) {
        auto arc = [&](int i) {
            double t = i / 16.;
            return Vec3{side * 10., 22 + 4 * 31 * t * (1 - t), end + 102 + 98 * t};
        };
        for (int i = 0; i < 16; ++i) {
            auto p = arc(i), q = arc(i + 1);
            b.beam(p, q, 1.85, 2, vermilion);
            b.beam(p - up * 4, q - up * 4, 1.56, 1.4, rust);
            b.beam(p, q - up * 4, .57, .53, vermilion);
            if (i % 2 == 0)
                b.beam(p, {p.x, 60, p.z}, .7, .7, vermilion);
        }
    }
}
// The four gray towers of the western crossing are open lattices, with the
// two suspension systems meeting on a single concrete island.
void bayTower(Builder& b, double z, double deck) {
    b.start();
    b.taper({0, -3, z}, {0, 8, z}, 35, 22, 32, 17, pier);
    b.box({0, 8, z}, 33, 1.4, 17.5, pierEdge);
    for (int s : {-1, 1}) {
        double x = 10.84 * s;
        b.taper({x, 8, z}, {x, deck, z}, 4.85, 11.4, 4.21, 9.4, iron);
        b.taper({x, deck, z}, {x, 158.3, z}, 4.21, 9.4, 2.93, 6.8, iron);
        for (int dir : {-1, 1}) {
            b.beam({x + 2 * s, 8, z + dir * 4.6}, {x + 1.8 * s, deck, z + dir * 4.2}, .54, .49, iron);
            b.beam({x + 1.8 * s, deck, z + dir * 4.2}, {x + 1.2 * s, 158.3, z + dir * 3}, .54, .49, iron);
        }
        b.box({x, 158.4, z}, 3.25, 2.6, 7.2, iron);
        b.box({x, 160, z}, .75, .78, .75, redLight);
    }
    for (auto pair : std::array<std::array<double, 3>, 2>{{{9, deck - 9, 3}, {deck + 5, 156, 4}}}) {
        auto [a, d, count] = pair;
        for (int i = 0; i < int(count); ++i) {
            auto low = std::lerp(a, d, i / count), high = std::lerp(a, d, (i + 1) / count);
            b.box({0, low, z}, 21.8, 1.42, 4.5, zinc);
            for (int s : {-1, 1}) {
                b.beam({-10.55, low, z + s * 1.6}, {10.55, high, z + s * 1.6}, 1.28, 1.32, zinc);
                b.beam({10.55, low, z + s * 1.6}, {-10.55, high, z + s * 1.6}, 1.19, 1.28, iron);
            }
        }
        b.box({0, d, z}, 21.8, 1.7, 4.6, zinc);
    }
}
void westernCrossing(Builder& b) {
    b.orient(bayChart(centerPier), bayChart(eastBay) - bayChart(westBay));
    constexpr double outer = 1083.5, inner = 378.5, end = 1449;
    auto section = [](double z) {
        double a = std::abs(z);
        // Cubic-free profile, with a crest over each shipping channel.
        double y = a < 730 ? 71.9 + 5.3 * smooth(0, 730, a)
                           : 77.2 - (z < 0 ? .000044 : .000027) * (a - 730) * (a - 730);
        return Section{{0, y, z}, {1, 0, 0}};
    };
    b.start();
    b.taper({0, -3, 0}, {0, 62, 0}, 40, 81, 34, 74, pier);
    b.box({0, 62, 0}, 35, 2, 76, pierEdge);
    for (int i = -2; i < 2; ++i)
        suspendedDeck(b, section(i * 17.), section((i + 1) * 17.), false, i + 2);
    for (int s : {-1, 1}) {
        b.box({s * 13.8, 64.5, 0}, 5.8, 7, 71, pier);
        for (int j = -2; j <= 2; ++j)
            b.box({s * 18., 32, j * 14.}, 1.6, 60, 2.8, pierEdge);
    }
    for (int s : {-1, 1}) {
        bayTower(b, s * inner, section(s * inner).middle.y);
        bayTower(b, s * outer, section(s * outer).middle.y);
        suspension(b, s * inner, s * outer, 48, 158, 158, 74.3, false, section);
        suspension(b, s * 34, s * inner, 23, 68, 158, 11, false, section);
        suspension(b, s * outer, s * end, 24, 158, section(s * end).middle.y - 3, 11, false, section);
        b.start();
        auto top = section(s * end).middle.y - 9;
        b.taper({0, 0, s * end}, {0, top, s * end}, 37, 59, 28, 48, pier);
        for (int i : {-1, 1})
            b.box({13. * i, top + 5, s * end}, 4.2, 13, 45, pierEdge);
        const int panels = s < 0 ? 32 : 10;
        auto approach = [&](double i) {
            double t = i / panels;
            auto y = std::lerp(top + 9, s < 0 ? 29. : 59., t);
            return Section{{0, y, s * (end + i * 15)}, {1, 0, 0}};
        };
        for (int j = 0; j < panels; ++j) {
            if (j % 12 == 0)
                b.start();
            auto a = approach(j), d = approach(j + 1);
            suspendedDeck(b, a, d, false, j);
            if (j % 6 == 4) {
                for (int k : {-1, 1})
                    b.beam(a.point(k * 7., -8), a.point(k * 7., -a.middle.y), 3.4, 4.1, pier);
                b.beam(a.point(-10, -9), a.point(10, -9), 5.5, 2.25, pierEdge);
            }
        }
    }
}

void easternCrossing(Builder& b) {
    b.orient(bayChart(eastTower), {.81, 0, -.586});
    b.start();
    b.taper({0, -1, 0}, {0, 6, 0}, 40, 40, 31, 31, pierEdge);
    // Four shafts splay apart below the cable saddle.
    for (int x : {-1, 1})
        for (int z : {-1, 1})
            b.taper({x * 7.4, 6, z * 7.4}, {x * 1.92, 159, z * 1.92}, 5.7, 5.7, 3, 3, whiteSteel);
    for (int i = 0; i < 9; ++i) {
        auto y = 24 + i * 16.;
        double size = std::lerp(15., 4., y / 159.);
        b.box({0, y, 0}, size, .94, size, zinc);
    }
    b.box({0, 159, 0}, 8, 2, 10, whiteSteel);
    b.box({0, 160.6, 0}, .9, 1.3, .9, redLight);
    for (int s : {-1, 1})
        for (int x : {-1, 1}) {
            int n = s < 0 ? 18 : 38;
            auto cable = [&](double i) {
                double f = i / n;
                double y = std::lerp(158., 62., f) - (s < 0 ? 34 : 99) * f * (1 - f);
                return Vec3{x * std::lerp(3., 36., f * (2 - f)), y, s * f * (s < 0 ? 180. : 385.)};
            };
            for (int i = 0; i < n; ++i) {
                if (i % 12 == 0)
                    b.start();
                auto a = cable(i), d = cable(i + 1);
                b.tube(a, d, .44, whiteSteel);
                if (i > 0)
                    b.tube(a, {x * 35.5, 62, a.z}, .13, zinc, 5);
            }
        }
    // Transition from the Yerba Buena tunnel into two carriageways, followed
    // by the white precast skyway curving toward the Oakland mudflats.
    auto path = [&](double x, double z, double y) {
        const auto delta = Vec3{x, y, z} - b.origin;
        return Vec3{dot(delta, b.xAxis), y, dot(delta, b.zAxis)};
    };
    struct Station {
        Vec3 center;
        double offset;
        double width;
    };
    std::vector<Station> route;
    auto curve = [&](Vec3 p, Vec3 middle, Vec3 q, int n, bool diverge = false) {
        for (int i = route.empty() ? 0 : 1; i <= n; ++i) {
            double t = double(i) / n;
            Vec3 v = middle * (2 * t * (1 - t)) + p * ((1 - t) * (1 - t)) + q * (t * t);
            double f = diverge ? smooth(0, 1, t) : 1.;
            route.push_back({v, std::lerp(10.4, 21., f), std::lerp(20.2, 27., f)});
        }
    };
    Vec3 tunnel = path(5970, -1908, 59), start{0, 62, -180}, end{0, 62, 385};
    Vec3 turn = path(7248, -2878, 52), shore = path(9250, -3226, 2.5);
    curve(tunnel, path(6160, -2218, 60), start, 30, true);
    curve(start, {0, 62, 102.5}, end, 41);
    curve(end, path(7040, -2843, 57), turn, 24);
    curve(turn, path(8540, -3118, 23), shore, 119);
    auto lane = [&](size_t i, int side) {
        const Vec3 before = route[i == 0 ? i : i - 1].center,
                   after = route[std::min(i + 1, route.size() - 1)].center;
        auto right = unit(cross(up, after - before));
        return Section{route[i].center + right * (side * route[i].offset), right};
    };
    for (size_t j = 0; j + 1 < route.size(); ++j) {
        if (j % 12 == 0)
            b.start();
        double width = route[j].width, farWidth = route[j + 1].width;
        for (int s : {-1, 1}) {
            auto r = lane(j, s), t = lane(j + 1, s);
            carriageway(b, r, t, width, farWidth, 5, -s);
            b.beam(r.point(0, -2.18), t.point(0, -2.18), width * .73, 3.1, pierEdge);
            for (int side : {-1, 1})
                b.beam(r.point(side * width * .5, .1), t.point(side * farWidth * .5, .1), .54, 1.75,
                       whiteSteel);
            if (j % 4 == 2)
                lightPole(b, r, s * width * .5, iron);
            if (s < 0)
                b.beam(r.point(-width * .5 - 1.78, -.45), t.point(-farWidth * .5 - 1.78, -.45), 3.82, .79,
                       pierEdge);
            double z = route[j].center.z;
            if (r.middle.y >= 8 && (((z <= -180 || z >= 385) && j % 7 == 0) || std::abs(z + 180) < .1 ||
                                    std::abs(z - 385) < .1)) {
                auto base = r.point(0, -r.middle.y);
                b.box(base + up * 1.8, 16, 6, 20, pier);
                b.taper(base + up * 3, r.point(0, -3.5), 8.5, 6, 15, 7, pierEdge);
            }
        }
    }
}

// Neighbouring panes may share an office, but a checkerboard of repeated
// windows is conspicuous from the air. Seed small clusters by wall and floor.
uint32_t variation(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

void transamerica(Builder& b) {
    b.building(pyramid, -9.14);
    constexpr Paint stone{0xdfd9cb}, shade{0xaea99d}, glassWall{0x435461, glass};
    b.box({0, -1.4, 0}, 54.8, 4.2, 54.8, shade);
    b.box({0, 7.4, 0}, 33.5, 14.4, 33.5, glassWall);
    b.box({0, 15, 0}, 44.6, 1.7, 44.6, stone);
    constexpr double shoulder = 195.4;
    auto width = [](double y) { return std::lerp(22.1, 6.1, (y - 15.8) / (shoulder - 15.8)); };
    for (int side = 0; side < 4; ++side) {
        auto front = ring(side * pi / 2), right = cross(up, front);
        auto face = [&](double x, double y, double out = 0.) {
            return front * (width(y) + out) + up * y + right * x;
        };
        // The first four floors sit inside the external diagonal truss.
        for (int i = 0; i < 4; ++i) {
            auto a = front * 21.75 + right * (11 * i - 22.) + up * 14.5;
            auto d = front * 21.75 + right * (11 * i - 11.) + up * 14.5;
            auto foot = front * 24 + right * (11 * i - 16.5);
            b.beam(foot, a, 1.48, 1.37, stone);
            b.beam(foot, d, 1.48, 1.37, stone);
            b.beam(foot, foot + up * 5.65, 1.32, 1.37, shade);
        }
        b.beam(front * 16.9 - right * 16.9 + up * 6.5, front * 16.9 + right * 16.9 + up * 6.5, .74, .44,
               shade);
        b.quad(face(-22.1, 15.8), face(22.1, 15.8), face(6.1, shoulder), face(-6.1, shoulder), stone);
        // Raised quartz surrounds and recessed glass, dimensioned in metres.
        for (int floor = 0; floor < 44; ++floor) {
            double y = 17.93 + floor * ((shoulder - 15.8) / 44.);
            int count = int((2 * width(y) - .45) / 2.14);
            for (int j = 0; j < count; ++j) {
                double x = 2.14 * (j - (count - 1) * .5);
                if (side % 2 == 0 && y > 114 && std::abs(x) < 3.85)
                    continue;
                auto p = face(x, y, .035);
                Paint pane{glassWall.rgb, office};
                if (variation(side * 4096 + floor * 64 + j / 2) % 100 < 14)
                    pane = {0xb4a083, litOffice};
                b.panel(p, right * .74, up * .915 + front * (-.0815), pane);
                auto lo = face(x, y - .97, .09), hi = face(x, y + .97, .09);
                // Sills and dim soffits leave a readable shadow at oblique angles.
                b.panel(lo, right * .84, up * .08, shade);
                b.panel(hi, right * .84, up * .087, shade);
                for (int s : {-1, 1})
                    b.panel(p + right * (.794 * s) + front * .045, right * .056, up * .93 + front * (-.0828),
                            shade);
            }
        }
        // Narrow aluminium fins on the 64.6 m openwork crown.
        for (int i = -6; i <= 6; ++i) {
            auto a = front * 6.1 + right * (i * .975) + up * shoulder;
            auto d = front * .61 + right * (i * .0975) + up * 259.8;
            b.beam(a, d, .21, .28, whiteSteel);
        }
        for (int i = 1; i < 14; ++i) {
            double f = i / 14.;
            double w = std::lerp(6.1, .61, f);
            auto p = front * w + up * std::lerp(shoulder, 259.8, f);
            b.beam(p - right * w, p + right * w, .22, .13, zinc);
        }
    }
    for (int s : {-1, 1}) {
        b.box({s * 8.78, 154.25, 0}, 9.1, 80.4, 6.26, stone);
        b.box({s * 13.31, 155.2, 0}, .5, 79.7, 5.82, pierEdge);
        b.box({s * 9.7, 194.5, 0}, 8.22, .86, 6.95, zinc);
        for (int i = 0; i < 20; ++i)
            b.box({s * 13.63, 117. + i * 3.98, 0}, .25, 1.7, 3.6, glassWall);
    }
    b.taper({0, shoulder, 0}, {0, 259.8, 0}, 11.95, 11.95, 1, 1, {0xb7b8b1, steel});
    b.box({0, 259.95, 0}, 1.35, .75, 1.35, lampLight);
}

// A gently bowed square plate, rounded into the corners. The perimeter shrinks
// above level 27, and the louvers get much denser around the screen at the top.
void salesforceTower(Builder& b) {
    b.building(salesforce, -45);
    constexpr int sides = 96;
    constexpr double crown = 278.9, floor = (crown - 10) / 60;
    auto skin = [](int segment, double y, double out = 0.) {
        double a = segment * (2 * pi / sides);
        auto p = ring(a);
        double u = std::max(0., (y - 122) / 204.);
        double w = 27.35 - 7.7 * u * u;
        return p * ((w + out) /
                    std::pow(std::pow(std::abs(p.x), 3.25) + std::pow(std::abs(p.z), 3.25), 1. / 3.25)) +
               up * y;
    };
    auto strip = [&](int i, double y0, double y1, double r0, double r1, Paint paint) {
        b.quad(skin(i, y0, r0), skin(i + 1, y0, r0), skin(i + 1, y1, r1), skin(i, y1, r1), paint);
    };
    for (int i = 0; i < sides; ++i) {
        strip(i, -3, 10, 0, 0, {0x355366, glass});
        if (i % 3 == 0)
            b.beam(skin(i, -1, .15), skin(i, 10, .15), .55, .54, zinc);
        for (int row = 0; row < 60; ++row) {
            auto low = 10 + row * floor;
            Paint panel{0x6892a7, office};
            uint32_t hash = variation(row * 128 + i / 2 + 2741);
            if (hash % 53 < 5)
                panel = {0x99a299, litOffice};
            else if (hash % 5 == 0)
                panel.rgb = 0x7c9fae;
            strip(i, low, low + 1.03, .04, .04, {0x688390, steel});
            strip(i, low + 1.03, low + floor, 0, 0, panel);
            strip(i, low + .16, low + .23, .01, .79, whiteSteel);
            strip(i, low + .23, low + .47, .79, .74, whiteSteel);
            strip(i, low + .47, low + .64, .74, 0, zinc);
            // Floor-to-floor vertical mullion, following the taper.
            auto a = skin(i, low, .08), d = skin(i, low + floor, .08);
            auto left = unit(skin(i - 1, low) - skin(i + 1, low)) * .061;
            b.quad(a + left, a - left, d - left, d + left, zinc);
        }
        for (int band = 0; band < 38; ++band) {
            double a = std::lerp(crown, 326., band / 38.);
            double d = std::lerp(crown, 326., (band + 1) / 38.);
            Paint p{0x8198ab, glass};
            if (band > 5) {
                auto sky = std::sin(6 * pi * i / sides + band * .14) +
                           .48 * std::cos(10 * pi * i / sides - band * .32);
                p = sky > .63 ? Paint{0x9bb9cf, lamp} : Paint{0x7297b6, lamp};
            }
            strip(i, a, d, 0, 0, p);
            strip(i, a, a + .43, .39, .39, whiteSteel);
        }
        b.quad(skin(i, 326, .36), skin(i + 1, 326, .36), skin(i + 1, 326, -.36), skin(i, 326, -.36),
               whiteSteel);
        strip(i, 311, 326, -.4, -.4, iron);
    }
    b.tube({0, 309, 0}, {0, 312, 0}, 20.7, iron, 48, true);
    b.box({0, 314, 0}, 17, 5, 16, zinc);
    for (int i = 0; i < 4; ++i)
        b.box(skin(i * 24, 326), .7, .82, .7, redLight);
}

// Raised round-head trim, with an optional window behind the opening.
void arch(Builder& b, Vec3 p, Vec3 right, double r, double h, Paint rim, bool glazed) {
    Vec3 back = cross(right, up) * (-.11);
    Vec3 spring = p + up * (h - r);
    if (glazed)
        b.panel((p + spring) * .5 + back, right * r, up * ((h - r) * .5), {0x36484f, glass});
    for (int s : {-1, 1}) {
        auto x = right * (s * r);
        b.beam(p + x, spring + x, .38, .4, rim);
    }
    for (int i = 0; i < 10; ++i) {
        auto curve = [&](int j) {
            double angle = pi * j / 10;
            return spring + right * (r * std::cos(angle)) + up * (r * std::sin(angle));
        };
        Vec3 a = curve(i), d = curve(i + 1);
        b.beam(a, d, .41, .4, rim);
        if (glazed && i == 4) {
            b.triangle(curve(6) + back, a + back, d + back, {0x36484f, glass});
        } else if (glazed && i < 4) {
            b.quad(curve(10 - i) + back, a + back, d + back, curve(9 - i) + back, {0x36484f, glass});
        }
    }
}

void coitTower(Builder& b) {
    b.building(coit, -14.6);
    constexpr Paint stone{0xe3dacc}, trim{0xc6bca9};
    b.box({0, 1, 0}, 22, 10, 22, stone);
    b.box({0, 6, 0}, 22.8, .58, 22.8, trim);
    b.tube({0, 6, 0}, {0, 7.6, 0}, 8, trim, 32, true);
    for (int i = 0; i < 96; ++i) {
        auto flute = [&](int j, double radius, double h) {
            double depth = .4 * std::sin((j % 8) * pi / 8);
            return ring(j * pi / 48, radius - depth) + up * h;
        };
        b.quad(flute(i, 5.83, 7.5), flute(i + 1, 5.83, 7.5), flute(i + 1, 5.51, 46), flute(i, 5.51, 46),
               stone);
    }
    b.tube({0, 45.4, 0}, {0, 46.6, 0}, 5.99, trim, 48, true);
    b.tube({0, 46, 0}, {0, 55, 0}, 3.91, {0x635f59}, 32);
    b.tube({0, 54, 0}, {0, 55.5, 0}, 5.75, stone, 48, true);
    for (int j = 0; j < 4; ++j) {
        auto front = ring(j * pi / 2), right = cross(up, front);
        for (int i = -2; i <= 2; ++i)
            arch(b, front * 11.2 + right * (i * 3.73) + up * .6, right, 1.22, 4.55, trim, true);
    }
    for (int j = 0; j < 8; ++j) {
        Vec3 front = ring(j * pi / 4), right = cross(up, front);
        auto p = front * 5.06;
        for (int level = 0; level < 2; ++level) {
            double y = 46.3 + level * 8.7;
            b.tube(ring((j + .5) * pi / 4, 5.09) + up * y, ring((j + .5) * pi / 4, 5.09) + up * (y + 7.95),
                   .69, stone, 8);
            arch(b, p + up * y, right, 1.51, 7.71, stone, false);
            b.beam(p + up * (y + .52) - right * 2, p + up * (y + .52) + right * 2, .44, 1.03, stone);
            if (level)
                b.beam(p + up * 62.61 - right * 2, p + up * 62.61 + right * 2, .68, .48, stone);
        }
        b.beam(p + up * 47.5 - right * 2, p + up * 47.5 + right * 2, .18, .17, trim);
    }
    for (int j = 0; j < 32; ++j) {
        auto a = ring(j * pi / 16, 5.35), d = ring((j + 1) * pi / 16, 5.35);
        b.beam(a + up * 63.35, d + up * 63.35, .9, 1.32, stone);
    }
}

void ferryBuilding(Builder& b) {
    // Local origin is the clock centre, 17.5 metres landward of the hall's centre.
    b.building(ferry, 53.75);
    constexpr Paint masonry{0xd3c0a6}, trim{0xf5e3ca}, slate{0x514e47, steel};
    b.box({0, 5.7, -17.5}, 202.4, 18.4, 46, masonry);
    b.box({0, 11.94, -17.5}, 202.9, .68, 46.7, trim);
    b.box({0, 15, -17.5}, 203.4, .72, 47, trim);
    b.taper({0, 15.2, -17.5}, {0, 18.75, -17.5}, 202.3, 46, 196, 5.9, {0xac664f});
    b.box({0, 19.07, -17.5}, 196, .8, 6.2, {0x788a8c, glass});
    for (int i = -19; i <= 19; ++i)
        b.box({i * 5., 19.52, -17.5}, .16, .18, 6.4, zinc);
    for (int side : {-1, 1}) {
        auto front = Vec3{0, 0, double(side)}, right = cross(up, front);
        auto base = Vec3{0, 0, -17.5} + front * 23.23;
        for (int i = -14; i <= 14; ++i) {
            if (side > 0 && i == 0)
                continue;
            auto middle = base + right * (6.85 * i);
            arch(b, middle + up * .32, right, 2.45, 10.9, trim, true);
            b.beam(middle + up * 5 - right * 2.44, middle + up * 5 + right * 2.44, .3, .27, trim);
            b.beam(middle + up * .3, middle + up * 11, .26, .24, trim);
            for (int j = -1; j <= 1; ++j)
                b.panel(middle + right * (1.65 * j) + up * 13.56, right * .59, up * .78, {0x466274, glass});
        }
    }
    for (int s : {-1, 1}) {
        auto right = Vec3{0, 0, -double(s)};
        for (int j = -2; j <= 2; ++j) {
            auto p = Vec3{s * 101.48, .42, -17.5} + right * (j * 7.85);
            arch(b, p, right, 2.72, 10.6, trim, true);
            b.beam(p + up * 5.65 - right * 2.7, p + up * 5.65 + right * 2.7, .34, .25, trim);
            b.beam(p, p + up * 10.55, .28, .23, trim);
            b.panel(p + up * 13.2, right * 2.1, up * .78, {0x466274, glass});
        }
    }
    b.box({0, 21, 0}, 12, 43.5, 11.6, masonry);
    for (int h : {17, 26, 35, 43, 50, 55})
        b.box({0, double(h), 0}, 12.9, .96, 12.9, trim);
    b.box({0, 46.5, 0}, 10.6, 7.2, 10.6, masonry);
    b.box({0, 52.5, 0}, 8.7, 5.5, 8.7, masonry);
    for (int j = 0; j < 4; ++j) {
        auto front = ring(j * pi / 2), right = cross(up, front);
        for (int i = -1; i <= 1; ++i) {
            arch(b, front * 6.25 + right * (i * 2.6) + up * 27, right, .98, 6.85, trim, true);
            arch(b, front * 5.54 + right * (i * 2.6) + up * 43.3, right, .97, 6.3, trim, true);
        }
        // Four legible 22-foot dials. A fixed reading keeps the mesh immutable.
        auto dial = front * 6.4 + up * 39;
        b.tube(dial - front * .66, dial, 3.57, slate, 32, true);
        b.tube(dial, dial + front * .14, 3.31, {0xf8eacc, lamp}, 32, true);
        dial = dial + front * .19;
        for (int i = 0; i < 12; ++i) {
            auto d = right * std::sin(i * pi / 6) + up * std::cos(i * pi / 6);
            b.beam(dial + d * 2.47, dial + d * 3.1, .19, .19, slate);
        }
        b.beam(dial, dial + right * 2.21 + up * 1.35, .19, .2, slate);
        b.beam(dial, dial - right * 1.44 + up * 1.1, .24, .25, slate);
    }
    b.taper({0, 55, 0}, {0, 61, 0}, 7.84, 7.84, 5.75, 5.75, {0xb87d54});
    b.box({0, 61, 0}, 6.9, .64, 6.9, trim);
    b.taper({0, 61, 0}, {0, 67.7, 0}, 6.2, 6.2, 1.35, 1.35, slate);
    b.tube({0, 67.4, 0}, {0, 71.65, 0}, .27, {0xc88b41, steel}, 8, true);
}

void sutroTower(Builder& b) {
    b.building(sutro);
    auto leg = [](int i, double y) {
        // Three inclined truss legs converge to a waist at the third platform.
        double r = y < 169 ? 26.9 - .096 * y : 10.676 + .123 * (y - 169);
        return ring(pi + i * 2 * pi / 3, r) + up * y;
    };
    auto stripe = [](double y) { return y >= 52 && (int(y / 26) & 1) == 0 ? scarlet : whiteSteel; };
    for (int i = 0; i < 3; ++i) {
        b.box(leg(i, 0), 8.2, 6, 8.2, pier);
        for (int j = 0; j < 36; ++j) {
            double y = 6.5 * j;
            auto p = leg(i, y), q = leg(i, y + 6.5);
            auto color = stripe(y);
            for (int k = 0; k < 3; k++) {
                auto a = ring(k * 2 * pi / 3, 2.08), d = ring((k + 1) * 2 * pi / 3, 2.08);
                b.beam(p + a, q + a, .71, .71, color);
                b.beam(p + a, q + d, .35, .35, color);
                b.beam(p + a, p + d, .35, .35, color);
            }
            if (j % 3 == 2)
                b.box(p, 4.9, .33, 4.9, zinc);
        }
        for (double y : {54., 114., 167., 198., 231.}) {
            auto p = leg(i, y), q = leg(i + 1, y), extent = unit(q - p);
            if (y > 220) {
                p = p - extent * 11.;
                q = q + extent * 11.;
            }
            auto color = stripe(y);
            for (int s : {-1, 1})
                b.beam(p + up * (s * 2), q + up * (s * 2), 1.8, 1.1, color);
            for (int j = 0; j < 11; ++j) {
                b.beam(p + (q - p) * (j / 11.) - up * 2, p + (q - p) * ((j + 1) / 11.) + up * 2, .65, .58,
                       color);
            }
            b.box(p + up * 3, 1.3, 1.7, 1.3, redLight);
            b.box(p + up * 6, 1.15, 5.1, 1.15, whiteSteel);
        }
        auto base = leg(i, 234);
        for (int j = 0; j < 8; ++j) {
            auto p = base + up * (8 * j);
            b.tube(p, p + up * 8, 1.77 - j * .13, j % 2 ? scarlet : whiteSteel, 10, true);
        }
        b.box(base + up * 64, .96, .88, .96, redLight);
    }
}

void palaceOfFineArts(Builder& b) {
    b.building(palace, 14.2);
    constexpr Paint travertine{0xd1a375}, cream{0xe1c393}, terra{0xb06648}, band{0x9b7150};
    b.tube({0, -2, 0}, {0, .35, 0}, 27.4, travertine, 64, true);
    for (int i = 0; i < 8; ++i) {
        auto outward = ring(i * pi / 4), right = cross(up, outward);
        auto plinth = [&](double y, double h, double width, double depth, Paint paint) {
            auto p = outward * 23 + up * y;
            b.beam(p - right * (width * .5), p + right * (width * .5), depth, h, paint);
        };
        plinth(2.8, 5.6, 11, 9.8, travertine);
        plinth(5.5, .72, 11.9, 10.55, cream);
        plinth(19.6, 28.8, 6.4, 6.1, travertine);
        plinth(32.9, 4.8, 10.7, 9.3, travertine);
        plinth(35.6, 1.1, 11.5, 10.4, cream);
        for (int k = -1; k <= 1; ++k) {
            auto foot = outward * (k == 0 ? 18.7 : 26.65) + right * (k * 3.87);
            b.tube(foot + up * 5.3, foot + up * 29.4, 1.18, cream, 14);
            for (double y : {6., 29.3, 30.1})
                b.tube(foot + up * (y - .41), foot + up * (y + .42), 1.64, travertine, 12, true);
        }
        auto face = ring((i + .5) * pi / 4);
        arch(b, face * 22.2 + up * 3.6, cross(up, face), 6.47, 27.6, cream, false);
    }
    for (int i = 0; i < 64; ++i) {
        auto a = ring(i * pi / 32, 24.4), d = ring((i + 1) * pi / 32, 24.4);
        b.beam(a + up * 32.8, d + up * 32.8, 1.7, 4.3, travertine);
        b.beam(a + up * 34.8, d + up * 34.8, 2.35, .86, cream);
        b.beam(a + up * 31.8, d + up * 31.8, 2, .5, band);
    }
    b.tube({0, 34.5, 0}, {0, 35.2, 0}, 24.8, terra, 64, true);
    b.tube({0, 34.9, 0}, {0, 36.8, 0}, 17.1, cream, 64, true);
    auto dome = [](int i, int j) {
        double angle = j * 1.53 / 12;
        return ring(i * pi / 32, 16.15 * std::cos(angle)) + up * (36.6 + 12.87 * std::sin(angle));
    };
    for (int i = 0; i < 64; ++i)
        for (int j = 0; j < 12; ++j) {
            auto a = dome(i, j), d = dome(i, j + 1);
            b.quad(a, dome(i + 1, j), dome(i + 1, j + 1), d, terra);
            if (i % 4 == 0)
                b.beam(a, d, .16, .16, band);
        }
    b.tube({0, 49.1, 0}, {0, 49.53, 0}, .95, cream, 12, true);
}

// Six edges, including the notch in the southeast corner. The upper floors
// recede from the east side while the Fremont Street facade stays nearly plumb.
void fremontTower(Builder& b) {
    b.building(fremont, -45);
    auto corner = [](int index, double y) {
        double u = std::clamp((y - 13.7) / 199.7, 0., 1.);
        double west = -18.43 + u * 1.35, east = 21.38 - u * 10.75, south = 18.86 - u * 4.2;
        Vec3 corners[] = {{west, y, -16.1}, {west, y, south}, {7.6, y, south},
                          {7.6, y, 8.55},   {east, y, 8.55},  {east, y, -16.1}};
        return corners[index % 6];
    };
    constexpr double steps[] = {13.7, 79.5, 149.5, 158.4, 213.4};
    constexpr double ridge[] = {222., 214.3, 214.3, 217.8, 217.8, 227.1};
    const Paint mullion{0x577685, steel};
    for (int side = 0; side < 6; ++side) {
        auto pt = [&](double h, double t) { return corner(side, h) * (1 - t) + corner(side + 1, h) * t; };
        Vec3 outward = unit(cross(pt(14, 1) - pt(14, 0), up));
        b.quad(pt(-3, 0), pt(-3, 1), pt(13.7, 1), pt(13.7, 0), {0x40535c, glass});
        for (int k = 0; k < 4; ++k) {
            auto low = steps[k], high = steps[k + 1];
            int rows = k == 2 ? 2 : int(std::round((high - low) / 4.16));
            int columns = std::max(2, int(length(pt(low, 1) - pt(low, 0)) / 1.88));
            for (int row = 0; row < rows; ++row) {
                double a = std::lerp(low, high, double(row) / rows);
                double d = std::lerp(low, high, (row + 1.) / rows);
                b.quad(pt(a, 0), pt(a, 1), pt(a + .45, 1), pt(a + .45, 0), mullion);
                for (int i = 0; i < columns; ++i) {
                    double u = double(i) / columns, v = (i + 1.) / columns;
                    Paint pane{i % 2 == 0 ? 0x4a7482u : 0x507b88u, office};
                    if (variation(side * 8192 + k * 1024 + row * 32 + i / 3) % 100 < 10)
                        pane = {0xa6987b, litOffice};
                    b.quad(pt(a + .45, u), pt(a + .45, v), pt(d, v), pt(d, u), pane);
                }
            }
            for (int i = 0; i < columns; ++i) {
                double u = double(i) / columns, v = (i + .073) / columns;
                auto n = outward * .048;
                b.quad(pt(low, u) + n, pt(low, v) + n, pt(high, v) + n, pt(high, u) + n, mullion);
            }
            b.beam(pt(low, 0), pt(low, 1), 1.26, k == 2 ? 2.1 : 1.08, whiteSteel);
            if (k != 2 && side != 2 && side != 3) {
                int t = (side + k + (k == 3)) % 2;
                b.beam(pt(low, t) + outward * .52, pt(high, 1 - t) + outward * .52, 1.36, 1.23, whiteSteel);
            }
        }
        auto a = pt(ridge[side], 0), d = pt(ridge[(side + 1) % 6], 1);
        b.beam(pt(-1, 0), a, 1.49, 1.52, whiteSteel);
        b.quad(pt(213.4, 0), pt(213.4, 1), d, a, {0x516672, glass});
        b.beam(pt(213.4, 0), pt(213.4, 1), 1.37, 1.56, whiteSteel);
        b.beam(a, d, 1.26, 1.2, zinc);
        b.triangle({0, 216, 0}, a, d, iron);
    }
    auto spire = corner(5, 227.1);
    b.taper(spire - up * .4, spire + up * 16.94, 1.6, 1.6, .4, .4, whiteSteel);
    b.box(spire + up * 17.24, .73, .68, .73, redLight);
}

template <typename F> void promenade(int block, int side, F place) {
    for (int j = 0; j < 25; ++j) {
        uint32_t seed = variation((block + 2) * 72 + j * 2 + (side + 1) / 2);
        double x = 144 * block - 68 + 5.65 * j + 1.4 * std::sin(j * 2.91 + block * 8. + side * 3.1);
        if (std::abs(x - 52) >= 6 && std::abs(x - 149) >= 5)
            place(x, seed);
    }
}

void transitCenter(Builder& b) {
    b.building(transit, -45);
    constexpr double garden = 21.7;
    constexpr Paint lawn{0x77934d}, walk{0xb9b5a6};
    for (int block = -1; block <= 1; block++) {
        if (block != -1)
            b.start();
        double middle = 144 * block;
        b.box({middle, 11, 0}, 144, 1.6, 44, zinc);
        b.box({middle, garden - 1, 0}, 144, 1.9, 52, whiteSteel);
        b.box({middle, garden - .08, 0}, 144, .32, 51.8, lawn);
        for (int s : {-1, 1}) {
            for (int j = -4; j <= 4; ++j) {
                auto x = middle + j * 16;
                if (std::abs(x - 118) > 15 && std::abs(x - 22) > 12 && std::abs(x + 100) > 12)
                    b.taper({x, -2, s * 12.}, {x, 11, s * 16.}, 2, 2, 3.2, 5.2, pierEdge);
            }
            // Wavy outer veil, clipped at a continuous cornice. The lower bus
            // level remains open between the columns.
            for (int j = -18; j < 18; ++j) {
                double x = middle + j * 4;
                auto wall = [=](double u, double v) {
                    auto wave = std::sin(u * 2 * pi / 26.5);
                    return Vec3{u, 10.6 + 10 * v, s * (21.8 + 4.5 * v + 1.28 * wave)};
                };
                for (int k = 0; k < 2; ++k) {
                    double a = .5 * k, d = a + .5, l = s > 0 ? x : x + 4, r = s > 0 ? x + 4 : x;
                    b.quad(wall(l, a), wall(r, a), wall(r, d), wall(l, d), k == 0 ? zinc : whiteSteel);
                }
                b.beam(wall(x, 0), wall(x + 4, 1), .27, .23, iron);
                b.beam(wall(x, 1), wall(x + 4, 0), .22, .22, zinc);
                auto edge = [&](double v) {
                    return Vec3{v, garden + .17, s * (17.6 + 1.84 * std::sin(.092 * v))};
                };
                b.beam(edge(x), edge(x + 4), 3.85, .18, walk);
            }
            b.box({middle, garden + .4, s * 25.86}, 144, .98, .37, zinc);
            promenade(block, s, [&](double x, uint32_t seed) {
                // Low planters give the promenade a continuous dark green edge.
                double z = 17.6 + 1.84 * std::sin(.092 * x) - 3.37;
                b.box({x, garden + .53, s * z}, 4.5 + (seed % 3), .86, 1.83, {0x435e2f});
            });
        }
    }
    // Two glazed pedestrian connections from the park into the towers.
    for (int s : {-1, 1}) {
        double x = s == 1 ? 148 : 51;
        b.box({x, garden - .24, s * 24.}, 5.1, .96, 14, walk);
        for (int k : {-1, 1}) {
            b.box({x + 2.5 * k, garden + .78, s * 24.}, .15, 1.32, 14, {0x76919a, glass});
            b.box({x + 2.5 * k, garden + 1.5, s * 24.}, .15, .12, 14, whiteSteel);
        }
    }
    // Garden paths, glass oculi and the western performance pavilion.
    b.start();
    b.box({36, garden + .22, 0}, 91, .32, 8, walk);
    b.box({-152, garden + .22, 0}, 25, .28, 29, walk);
    b.taper({-154, garden + .32, 0}, {-154, garden + 5.9, 0}, 14, 23, 11, 21, whiteSteel);
    for (double x : {-76., 50., 150.}) {
        if (x > 0)
            b.start();
        auto lens = [&](int i, double f) {
            auto n = ring(i * pi / 12);
            return Vec3{x + n.x * 9 * f, garden + .35 + (1 - f * f) * 3, n.z * 6.5 * f};
        };
        for (int i = 0; i < 24; ++i) {
            auto a = lens(i, 1), d = lens(i + 1, 1), p = lens(i, .66), q = lens(i + 1, .66);
            b.quad(a, d, q, p, {0x6694a9, glass});
            b.triangle(lens(i, 0), p, q, {0x91b6c0, glass});
            b.beam(a, d, .33, .42, zinc);
            if (i % 2 == 0) {
                b.beam(a, p, .11, .11, zinc);
                b.beam(p, lens(i, 0), .11, .11, zinc);
            }
        }
    }
}
// The three parts of the cellhouse occupy the high spine of Alcatraz.
// The adjacent lighthouse and steel tank sit at different ground levels.
void alcatraz(Builder& b) {
    constexpr Paint stucco{0xd9d1bd}, joint{0xb8aa92}, tile{0xaf8971}, roof{0xbdb9ad};
    constexpr Paint pane{0x334450, glass}, ironwork{0x5c625e, steel};
    b.orient({885, 39.6, -3739}, {.706, 0, .708});
    b.start();
    // Cellhouse, administration and hospital wings, parallel roof lanterns.
    b.box({0, 3, 0}, 37, 18, 64, stucco);
    b.box({0, 12, 0}, 38, .47, 65, roof);
    for (double z : {-22., 22.}) {
        b.box({0, 3, z}, 46, 19, 19, stucco);
        b.box({0, 12.85, z}, 47, .7, 20, roof);
    }
    b.box({0, 2, 38}, 35, 20, 14, stucco);
    b.box({0, 12.1, 38}, 35.8, .62, 14.8, roof);
    for (double x : {-11., 0., 11.}) {
        for (int i = 0; i < 8; ++i) {
            double z = -26.25 + 7.5 * i;
            b.box({x, 13.45, z}, 2.1, 1.8, 5.9, pane);
            b.box({x, 14.45, z}, 2.6, .28, 6.28, whiteSteel);
        }
    }
    for (double s : {-1., 1.}) {
        for (int i = -8; i <= 8; ++i) {
            double z = 3.5 * i;
            double x = (std::abs(z) > 12.5 ? 23. : 18.5) * s;
            b.box({x, 6.6, z}, .14, 8.4, 1.87, pane);
            for (double y : {4.7, 7.3, 9.9})
                b.box({x, y, z}, .28, .17, 2, joint);
            b.box({x, 6.6, z}, .25, 8.5, .14, joint);
        }
        for (int i = -4; i <= 4; ++i)
            for (double y : {3.7, 7.3, 10.4})
                b.box({3.7 * i, y, 45 * s}, 1.64, 1.85, .15, pane);
    }
    // White fluted lighthouse, dark bronze gallery and glazed lantern.
    b.orient({941, 41.7, -3698}, {0, 0, 1});
    constexpr Paint lime{0xf1e9d6}, bronze{0x383e3c, steel};
    b.tube({0, -3, 0}, {0, 2, 0}, 3.08, joint, 12, true);
    for (int i = 0; i < 6; ++i) {
        Vec3 a = ring(i * pi / 3), c = ring((i + 1) * pi / 3);
        b.quad(a * 2.84, c * 2.84, c * 1.68 + up * 24, a * 1.68 + up * 24, lime);
        b.tube(a * 2.84, a * 1.68 + up * 24, .14, lime, 6);
    }
    b.tube(up * 23.5, up * 24.55, 2.38, lime, 16, true);
    b.tube(up * 24.55, up * 24.87, 2.76, bronze, 16, true);
    b.tube(up * 24.87, up * 27.74, 1.29, pane, 12, true);
    for (int i = 0; i < 12; ++i) {
        Vec3 a = ring(i * pi / 6), c = ring((i + 1) * pi / 6);
        b.tube(a * 2.56 + up * 24.85, a * 2.56 + up * 25.93, .053, bronze, 5);
        b.tube(a * 2.56 + up * 25.93, c * 2.56 + up * 25.93, .052, bronze, 5);
        b.tube(a * 1.3 + up * 24.77, a * 1.3 + up * 27.78, .071, bronze, 6);
        b.triangle(a * 1.67 + up * 27.7, c * 1.67 + up * 27.7, up * 28.8, bronze);
    }
    b.tube(up * 28.45, up * 29.1, .12, bronze, 6, true);
    // The open truss under the reservoir is visible through the skyline.
    b.orient({797, 29.8, -3844}, {0, 0, 1});
    constexpr Paint enamel{0xe5dfcf};
    b.tube(up * 17.6, up * 26.8, 5.9, enamel, 24, true);
    b.tube(up * 17.3, up * 17.7, 6.08, ironwork, 24, true);
    for (int i = 0; i < 24; ++i) {
        Vec3 a = ring(i * pi / 12), c = ring((i + 1) * pi / 12);
        b.triangle(a * 6.29 + up * 26.75, c * 6.29 + up * 26.75, up * 28.65, tile);
        b.quad(a * 3.3 + up * 15.1, c * 3.3 + up * 15.1, c * 5.9 + up * 17.6, a * 5.9 + up * 17.6, joint);
        b.tube(a * 6.03 + up * 17.45, a * 6.03 + up * 18.6, .044, ironwork, 5);
        b.tube(a * 6.03 + up * 18.6, c * 6.03 + up * 18.6, .044, ironwork, 5);
    }
    b.tube(up * 15.04, up * 15.2, 3.32, joint, 24, true);
    b.tube(up * (-4.), up * 16, .56, joint, 12, true);
    for (int i = 0; i < 6; ++i) {
        Vec3 a = ring(i * pi / 3), c = ring((i + 1) * pi / 3);
        b.tube(a * 6. - up * 4, a * 4.6 + up * 17.3, .251, enamel);
        for (int j = 0; j < 3; j++) {
            double h0 = j * 5.7, h1 = h0 + 5.7;
            double r0 = 5.76 - .38 * j, r1 = r0 - .38;
            b.tube(a * r0 + up * h0, c * r1 + up * h1, .089, ironwork, 6);
            b.tube(c * r0 + up * h0, a * r1 + up * h1, .089, ironwork, 6);
            b.tube(a * r1 + up * h1, c * r1 + up * h1, .102, enamel, 6);
        }
    }
}
constexpr Geo above(Geo site, double height) {
    return {site.lat, site.lon, height};
}
struct Model {
    LandmarkPin pin;
    void (*build)(Builder&);
};
constexpr Model catalog[] = {
    {{"Golden Gate Bridge", {37.8199, -122.4783, 3300}}, goldenGate},
    {{"Bay Bridge", above(centerPier, 3800)},
     [](Builder& b) {
         westernCrossing(b);
         easternCrossing(b);
     }},
    {{"Transamerica Pyramid", above(pyramid, 1000)}, transamerica},
    {{"Salesforce Tower", above(salesforce, 1250)}, salesforceTower},
    {{"Coit Tower", above(coit, 820)}, coitTower},
    {{"Ferry Building", above(ferry, 850)}, ferryBuilding},
    {{"Sutro Tower", above(sutro, 1500)}, sutroTower},
    {{"Palace of Fine Arts", above(palace, 800)}, palaceOfFineArts},
    {{"181 Fremont", above(fremont, 900)}, fremontTower},
    {{"Salesforce Transit Center", above(transit, 1000)}, transitCenter},
    {{"Alcatraz Island", {37.82665, -122.423, 1800}}, alcatraz},
};
} // namespace
std::vector<Plant> rooftopGarden() {
    Builder b;
    b.building(transit, -45);
    std::vector<Plant> trees;
    auto add = [&](double x, double z, unsigned seed) {
        Vec3 point = b.origin + b.rotate({x, 21.78, z});
        trees.push_back({point, 4.3 + (seed % 52) * .103, variation(seed)});
    };
    for (int block = -1; block <= 1; block++)
        for (int side : {-1, 1})
            promenade(block, side, [&](double x, uint32_t seed) {
                if (seed % 13 > 0)
                    add(x, side * (9.5 + (seed % 35) * .11), seed);
                if ((seed >> 5) % 3 > 0)
                    add(x + 1.7, side * (21.8 + (seed % 21) * .087), seed >> 3);
                if ((seed >> 3) % 2 == 0 && std::abs(x + 76) > 10 && x < -15 && x > -126)
                    add(x + 1.8, side * 4.35, seed >> 6);
            });
    return trees;
}
std::vector<LandmarkPin> landmarkPins() {
    std::vector<LandmarkPin> pins;
    for (const auto& model : catalog)
        pins.push_back(model.pin);
    return pins;
}
std::vector<Landmark> landmarks() {
    Builder b;
    for (const auto& model : catalog) {
        b.name = model.pin.name;
        model.build(b);
    }
    return std::move(b.meshes);
}
bool replacesFootprint(float x, float z, float height) {
    // Use the full outline in the source. A store or adjoining garage near an
    // anchor is still an independent feature, even within the horizontal tolerance.
    auto match = [&](Geo at, double tolerance, double lo, double hi) {
        if (height < lo || height > hi)
            return false;
        Vec3 p = bayChart(at);
        return std::abs(p.x - x) < tolerance && std::abs(p.z - z) < tolerance;
    };
    auto island = [&](float east, float south, float metres) {
        return std::abs(x - east) < 2 && std::abs(z - south) < 2 && std::abs(height - metres) < 1.f;
    };
    return island(941, -3698, 26) || island(797, -3844, 6.2f) || island(885, -3739, 6.3f) ||
           island(918, -3716, 10.9f) || match(pyramid, 12, 238, 275) || match(salesforce, 14, 300, 345) ||
           match(coit, 7, 54, 70) || match(ferry, 18, 12, 24) || match(sutro, 8, 280, 310) ||
           match(palace, 8, 42, 53) || match(fremont, 10, 238, 252) || match(transit, 16, 27, 32);
}
} // namespace frog
