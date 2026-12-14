#include "city_landmarks.hpp"
#include <algorithm>
#include <array>
#include <vector>

namespace frog {
namespace {
using namespace architecture;

// Local +z faces the harbour. Lengths from the NPS survey are in metres.
// The copper sheets and pedestal are illuminated from below at night.
constexpr Paint oxide{0x406e9e91}, aged{0x40507d74}, seam{0x405d8c80}, edge{0x4085b3a4}, deep{0x40203634},
    ashlar{0x40ab9682}, wallStone{0x409a897a}, sunStone{0x40bca890}, darkStonework{0x40645447},
    plinth{0x40c1b29f}, joints{0x40857869}, rampart{0x908879}, walk{0xaea698}, railing{0x5e5955, steel};

void join(Builder& b, Vec3 a, Vec3 c, Vec3 d, Vec3 e, Paint p) {
    // Adjacent sheets have different slopes, especially around the shoulders.
    b.triangle(a, c, d, p);
    b.triangle(a, d, e, p);
}

void fortWood(Builder& b) {
    // Eleven points, starting with the one under the main entrance stair.
    auto point = [](int i) { return ring(i * pi / 11. - pi * .5, i % 2 ? 37.7 : 49.9); };
    for (int i = 0; i < 22; ++i) {
        auto a = point(i), c = point(i + 1);
        auto A = a + up * 9.3, C = c + up * 9.3;
        b.quad(a - up * 5., c - up * 5., C, A, rampart);
        b.triangle(up * 9.3, A, C, walk);
        b.beam(A, C, .65, 1.49, rampart);
        b.beam(A + up * .74, C + up * .74, .88, .22, plinth);
        b.beam(A - up * .72, C - up * .72, .35, .29, joints);
        auto t = unit(c - a), n = cross(t, up);
        for (int j = 0; j < 6; ++j) {
            auto p = a + (c - a) * ((j + .5) / 6.);
            b.panel(p + n * .047 + up * .84, t * .31, up * .44, darkStonework);
        }
        if (i % 2 == 0) {
            b.beam(A + n * .36 - t * .31 - up * 1.16, A - n * .17 + t * .92 - up * 1.16, .89, .78, joints);
            b.tube(A + up * .49, A + up * 1.12, .44, ashlar, 8, true);
        }
    }

    b.box(up * 11.38, 39.7, 4.25, 39.7, rampart);
    b.box(up * 13.78, 40., .6, 40., plinth);
    b.box(up * 15.92, 25.4, 3.72, 25.4, wallStone);
    b.box(up * 17.93, 25.9, .48, 25.9, plinth);
    for (int i = 0; i < 4; ++i) {
        auto n = ring(i * pi * .5), t = cross(up, n);
        for (int j = 0; j < 24; ++j) {
            b.beam(n * (27.48 - j * .32) + up * (9.4 + j * .201) - t * 5.85,
                   n * (27.48 - j * .32) + up * (9.4 + j * .201) + t * 5.85, .37, .25, walk);
        }
        for (int s : {-1, 1}) {
            auto side = t * (s * 5.74);
            auto a = n * 27.52 + side + up * 10.24, c = n * 19.94 + side + up * 14.83;
            b.beam(a, c, .59, .9, plinth);
            b.beam(a - up * .71, c - up * .71, .75, 1.02, rampart);
            // The approaches turn up against the foundations.
            for (int j = 0; j < 21; ++j) {
                auto o = t * (s * (13.6 - j * .32)) + up * (14.16 + j * .19);
                b.beam(o + n * 12.55, o + n * 16.83, .38, .24, walk);
            }
            b.beam(n * 16.72 + t * (s * 13.85) + up * 14.9, n * 16.72 + t * (s * 6.97) + up * 18.91, .57, 1.3,
                   plinth);
            b.beam(n * 13.1 + t * (s * 12.9) + up * 18.6, n * 13.1 + t * (s * 10.43) + up * 18.6, .66, .88,
                   ashlar);
            b.beam(n * 19.56 + t * (s * 6.07) + up * 14.43, n * 19.56 + t * (s * 19.9) + up * 14.43, .59, .68,
                   walk);
        }
        auto opening = n * 12.76 + up * 15.52;
        b.panel(opening, t * 1.15, up * 1.52, darkStonework);
        b.beam(opening - t * 1.46 + up * 1.5, opening + t * 1.46 + up * 1.5, .45, .26, sunStone);
    }
}

void pedestal(Builder& b) {
    auto block = [&](double low, double high, double width, Paint p) {
        b.box(up * ((low + high) * .5), width, high - low, width, p);
    };
    b.taper(up * 18., up * 21.8, 19.54, 19.54, 18.6, 18.6, wallStone);
    block(21.67, 22.2, 19.55, ashlar);
    block(22.18, 24., 18.92, wallStone);
    block(23.98, 24.35, 19.49, plinth);
    block(24.31, 25.16, 19.24, ashlar);
    block(25.14, 25.42, 18.94, sunStone);
    block(25.4, 29.87, 17.66, ashlar);
    block(29.76, 30.17, 18.1, sunStone);
    block(30.12, 31.25, 17.13, ashlar);
    block(31.2, 36.54, 14.14, darkStonework);
    block(36.46, 37.55, 16.4, wallStone);
    b.taper(up * 37.46, up * 38.7, 16.5, 16.5, 17.66, 17.66, ashlar);
    block(38.63, 39.06, 18.12, sunStone);
    block(39.04, 39.34, 17.62, joints);
    block(39.28, 39.89, 18.2, ashlar);
    block(39.88, 42.36, 13.41, wallStone);
    block(42.3, 42.7, 14.1, sunStone);
    block(42.68, 44.25, 13.28, ashlar);
    b.taper(up * 44.2, up * 45.35, 13.34, 13.34, 14.2, 14.2, sunStone);
    block(45.29, 45.54, 14.31, plinth);
    block(45.52, 46.94, 12.54, oxide);

    for (int i = 0; i < 4; ++i) {
        auto n = ring(i * pi * .5), t = cross(up, n);
        for (int j = -4; j <= 4; ++j) {
            auto boss = n * 9.41 + t * (j * 1.99) + up * 23.;
            b.tube(boss, boss + n * .26, .74, joints, 12, true);
            b.tube(boss + n * .24, boss + n * .36, .62, ashlar, 12, true);
            b.box(boss + n * .03 + up * 1.79, .67, .56, .67, sunStone);
        }
        for (int j = -3; j <= 3; j += 2) {
            auto p = n * 7.91 + t * (j * 1.51);
            b.box(p + up * 33.8, 1.04, 5.54, 1.04, ashlar);
            b.box(p + up * 31.27, 1.21, .49, 1.21, plinth);
            b.box(p + up * 36.32, 1.35, .45, 1.35, plinth);
        }
        for (int j = -1; j <= 1; ++j) {
            auto bay = n * 7.093 + t * (j * 3.03) + up * 33.8;
            b.panel(bay, t * 1.21, up * 2.56, darkStonework);
            b.panel(bay + n * .07 - up * 1.94, t * .87, up * .7, j ? joints : deep);
        }
        // Rusticated corners between the medallions and observation deck.
        for (int j = 0; j < 14; ++j)
            for (int s : {-1, 1}) {
                double y = 25.85 + .83 * j, off = 8.87 - .045 * j;
                double w = (j % 2) ? 1.78 : 1.36;
                auto c = n * off + t * (s * (off - w)) + up * y;
                b.beam(c - t * (w - .05), c + t * (w - .05), .59, .74, j % 3 ? wallStone : ashlar);
            }
        b.panel(n * 6.74 + up * 41., t * .68, up * 1.12, deep);
        b.beam(n * 8.53 - t * 8.55 + up * 40.31, n * 8.53 + t * 8.55 + up * 40.31, .6, .91, wallStone);
        for (int j = -4; j <= 4; ++j)
            b.box(n * 8.53 + t * (j * 2.11) + up * 40.49, .49, 1.2, .49, plinth);
        b.beam(n * 8.54 - t * 8.53 + up * 41., n * 8.54 + t * 8.53 + up * 41., .1, .1, railing);
        b.beam(n * 6.24 - t * 6.24 + up * 46.93, n * 6.24 + t * 6.24 + up * 46.93, .12, .19, edge);
    }
}

// A sheet carries one normal per point, except over creases. Sharing the
// curved skin avoids emitting six independent vertices per quadrilateral.
template <class Position> void sheet(Builder& b, int columns, int rows, Paint paint, Position position) {
    auto& mesh = b.meshes.back();
    auto first = uint32_t(mesh.vertices.size());
    std::vector<Vec3> points, normals;
    for (int j = 0; j <= rows; ++j)
        for (int i = 0; i < columns; ++i)
            points.push_back(position(i, j));
    for (int j = 0; j <= rows; ++j)
        for (int i = 0; i < columns; ++i) {
            auto k = j * columns + i;
            auto t =
                points[j * columns + (i + 1) % columns] - points[j * columns + (i + columns - 1) % columns];
            auto v = points[std::min(j + 1, rows) * columns + i] - points[std::max(j - 1, 0) * columns + i];
            auto n = unit(cross(t, v));
            normals.push_back(n);
            b.vertex(points[k], n, 0., 0., {paint.rgb | 0x10000000u});
        }
    auto triangle = [&](int i, int k, int m) {
        auto n = unit(cross(points[k] - points[i], points[m] - points[i]));
        for (auto j : {i, k, m}) {
            if (dot(n, normals[j]) > .52)
                mesh.indices.push_back(first + j);
            else {
                mesh.indices.push_back(uint32_t(mesh.vertices.size()));
                b.vertex(points[j], n, 0., 0., {paint.rgb | 0x10000000u});
            }
        }
    };
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < columns; ++i) {
            int a = j * columns + i, c = j * columns + (i + 1) % columns;
            triangle(a, c, c + columns);
            triangle(a, c + columns, a + columns);
        }
}

// A closed series of elliptical sections, with the long axis lying in x.
// Distort each surface locally for hammered sheet folds and facial relief.
struct Section {
    double y, x, z, w, d;
};
template <class Shape>
void lathe(Builder& b, std::initializer_list<Section> sections, int count, Paint p, Shape shape) {
    auto at = [&](Section s, int i) {
        double a = 2. * pi * i / count;
        return shape(Vec3{s.x + s.w * std::sin(a), s.y, s.z + s.d * std::cos(a)}, a);
    };
    auto low = *sections.begin(), high = *(sections.end() - 1);
    for (int i = 0; i < count; ++i) {
        b.triangle({low.x, low.y, low.z}, at(low, i + 1), at(low, i), p);
        b.triangle({high.x, high.y, high.z}, at(high, i), at(high, i + 1), p);
    }
    sheet(b, count, int(sections.size()) - 1, p, [&](int i, int j) { return at(sections.begin()[j], i); });
}
void cast(Builder& b, std::initializer_list<Section> rings, Paint p = oxide, int sides = 16) {
    lathe(b, rings, sides, p, [](Vec3 v, double) { return v; });
}
void bead(Builder& b, Vec3 c, Vec3 r, Paint p, int count = 10) {
    cast(b,
         {{c.y - r.y, c.x, c.z, r.x * .24, r.z * .24},
          {c.y - .7 * r.y, c.x, c.z, r.x * .73, r.z * .73},
          {c.y, c.x, c.z, r.x, r.z},
          {c.y + .7 * r.y, c.x, c.z, r.x * .73, r.z * .73},
          {c.y + r.y, c.x, c.z, r.x * .24, r.z * .24}},
         p, count);
}

void robes(Builder& b) {
    // Pleated tunic, weight on the straight leg to the viewer's right.
    lathe(b,
          {{46.91, 0., -.44, 5.88, 5.78},
           {47.45, .07, -.54, 5.26, 5.55},
           {49., .31, -.48, 4.9, 5.2},
           {51., .64, -.49, 4.57, 4.97},
           {54.9, .68, -.31, 4.49, 4.89},
           {60., .28, .2, 4.12, 4.45},
           {64., .34, .2, 3.97, 3.95},
           {66., .22, .08, 3.81, 3.54},
           {68., .18, .04, 3.73, 3.42},
           {70.43, .01, .04, 3.98, 3.62},
           {72., -.05, -.09, 4.07, 3.51},
           {73.09, -.19, -.13, 3.82, 2.81},
           {74.06, -.32, -.05, 3.59, 2.41},
           {74.91, -.42, -.02, 2.2, 1.85}},
          80, aged, [](Vec3 p, double a) {
              double f = a + .065 * std::sin(.26 * p.y + a) + .015 * (p.y - 59.);
              double pleat = .177 * std::sin(14 * f) + .129 * std::cos(18 * f) + .117 * std::cos(25 * f);
              double tuck = smooth(49., 54., p.y) * (1. - smooth(70., 74.4, p.y));
              return p + ring(a - pi * .5) * (pleat - .83 * tuck);
          });
    // A free hanging hem below the knees and a second sheet turning up to
    // the left shoulder. Both sit over the same tunic. Use the distance to
    // the diagonal fold to gather the cloth into broad shadowed rolls.
    auto sweep = [](double a, double t, int layer) {
        double s = std::sin(a), c = std::cos(a);
        double y0 = layer == 0 ? 52.78 + 4.31 * std::sin(a + .14) + .73 * std::sin(4. * a)
                               : 65.7 + 6.8 * std::sin(a + .18) + .49 * std::sin(3. * a);
        double q = 1. - t;
        double y = y0 * q + (74.15 - .86 * s + .36 * c) * t;
        double lower = std::clamp((64. - y) * .095, 0., 1.);
        double neck = smooth(70.8, 74.96, y);
        double angle = a - .057 * (y - 59.) + .092 * std::sin(4. * a + y * .29);
        double f = y - 64.21 - 7.6 * std::sin(a + .13);
        auto bell = [](double k) { return 1. / (1. + k * k); };
        double wave = .19 * std::cos(angle * 9.) + .12 * std::sin(angle * 17.) + .067 * std::sin(angle * 26.);
        double roll = .63 * bell((f + 1.91) * .57) - .24 * bell((f + .4) * .72) + .49 * bell((f + 6.1) * .8) +
                      .28 * bell((f - 3.1) * 1.27);
        double drop = 1. - smooth(.74, .99, s);
        double fold = wave * (1. - .52 * neck) + .36 * q * q * q * drop + roll * (.53 + .47 * drop);
        if (layer == 1)
            fold += .26 + .16 * drop + .104 * std::sin(2.79 * f);
        double ruffle = std::sin(2.18 * f + .5 * std::sin(.49 * y) + .95 * s);
        fold += .19 * ruffle * smooth(58., 67., y);
        double width = 4.13 + .51 * lower + fold - 1.13 * neck;
        double depth = 4.07 + 1.11 * lower + fold - 1.83 * neck;
        double dx = .12 + .37 * lower - .55 * neck;
        return Vec3{dx + s * width, y, -.18 + c * depth};
    };
    for (int l = 0; l < 2; ++l) {
        int n = l == 1 ? 26 : 41;
        int count = 100;
        sheet(b, count, n, oxide, [&](int i, int j) { return sweep(2. * pi * i / count, double(j) / n, l); });
        for (int i = 0; i < count; ++i) {
            double a = 2. * pi * i / count, d = 2. * pi * (i + 1) / count;
            auto p = sweep(a, 0, l), r = sweep(d, 0, l);
            auto inset = [](Vec3 v, double y) { return Vec3{v.x * .68, v.y + y, v.z * .68}; };
            join(b, inset(p, .26), inset(r, .26), r, p, aged);
            auto P = sweep(a, 1, l), R = sweep(d, 1, l);
            join(b, P, R, inset(R, .22), inset(P, .22), oxide);
        }
    }
    // Ankle and toes at the forward edge of the right sandal.
    bead(b, {1.79, 47.24, 4.47}, {1.57, .49, 1.04}, seam);
    for (int i = 0; i < 5; ++i)
        bead(b, {.82 + .42 * i, 47.21, 5.04 - .07 * i}, {.32, .29, .53}, oxide, 7);
    // The low, looped train running down the left arm.
    lathe(b,
          {{59.44, 4.82, -1.32, .54, .48},
           {60.4, 5.09, -1.34, 1.02, .86},
           {64., 5.52, -.65, 1.12, 1.44},
           {66.12, 5.24, -.23, 1.05, 1.71},
           {69.42, 4.29, -.14, 1.29, 1.78},
           {72.52, 3.09, -.45, 1.02, 1.48},
           {73.5, 2.31, -.57, .68, .97}},
          24, oxide,
          [](Vec3 v, double a) { return v + ring(a - pi * .5) * (.13 * std::cos(7. * a - .24 * v.y)); });
}

void tablet(Builder& b) {
    cast(b,
         {{63.18, 5.11, .54, 1., 1.23},
          {64.36, 5.28, 1.04, 1.33, 1.79},
          {66.4, 6.05, 1.74, 1.36, 1.29},
          {67.86, 7.17, 2.06, 1.18, 1.22},
          {69.3, 7.98, 2.47, .85, .96}},
         seam);
    Vec3 c{6.24, 67.64, 3.3}, u = unit({.76, -.44, -.48}), v = unit({.5, .86, 0.});
    Vec3 n = unit(cross(u, v));
    auto face = [&](double x, double y, double z) { return c + u * x + v * y + n * z; };
    b.panel(c + n * .305, u * 2.07, v * 3.595, oxide);
    b.panel(c - n * .305, v * 3.595, u * 2.07, aged);
    for (int s : {-1, 1}) {
        b.panel(c + u * (2.07 * s), v * (3.595 * s), n * .305, seam);
        b.panel(c + v * (3.595 * s), n * (.305 * s), u * 2.07, edge);
        // A narrow raised border keeps its own shadow at steep angles.
        b.beam(face(1.91 * s, -3.48, .31), face(1.91 * s, 3.48, .31), .048, .056, edge);
        b.beam(face(-1.92, 3.47 * s, .31), face(1.92, 3.47 * s, .31), .055, .057, edge);
    }
    // Raised characters in three lines. Each path fits a 2 by 2 grid.
    auto inscribe = [&](double y, double w, std::initializer_list<std::string_view> letters) {
        double x = -.5 * w * (letters.size() - .3);
        for (auto path : letters) {
            Vec3 prev{};
            bool connected = false;
            for (char ch : path) {
                if (ch == ' ') {
                    connected = false;
                    continue;
                }
                int k = ch - '0';
                auto p = face(x + .35 * w * (k % 3), y + .51 * w * (k / 3), .337);
                if (connected)
                    b.beam(prev, p, .051, .055, edge);
                connected = true;
                prev = p;
            }
            x += w;
        }
    };
    inscribe(1.76, .71, {"3017 68", "6028", "602", "648 41"});
    inscribe(.52, .68, {"71 68 02", "618"});
    inscribe(-.88, .393, {"06482", "067528", "8602", "8602", "602", "62 08", "62 08", "618", "71 68 02"});
    for (int i = 0; i < 4; ++i) {
        double h = 1.52 - .51 * i;
        auto knuckle = face(2.06, h, .24);
        bead(b, knuckle, {.42, .37, .42}, oxide, 8);
        b.tube(knuckle, face(1.13 + .12 * i, h - .16, .45), .25, oxide, 8, true);
        b.tube(knuckle, face(2.21, h - .28, -.77), .31, oxide, 8);
    }
}

void torch(Builder& b) {
    // Right arm rises clear of the sleeve before meeting the shaft.
    cast(b,
         {{72.62, -2.71, .07, 1.73, 1.67},
          {75.09, -3.6, .46, 1.68, 1.56},
          {78., -4.03, .68, 1.04, 1.12},
          {80.31, -4.32, .97, .99, 1.02},
          {82.81, -4.34, 1.39, .81, .83},
          {84.96, -4.54, 1.57, .72, .75},
          {86.93, -4.57, 1.84, .88, .84},
          {87.9, -4.63, 1.89, .5, .62}},
         oxide, 22);
    lathe(b,
          {{69.9, -3.27, .24, 1.27, 1.62},
           {71.44, -3.87, .11, 1.24, 2.1},
           {73.16, -4.13, .35, 1.51, 2.18},
           {74.4, -4.1, .29, 1.83, 2.24},
           {75.85, -3.86, .23, 1.75, 2.13},
           {77.4, -3.86, .33, 1.42, 1.7},
           {77.56, -3.92, .36, 1.14, 1.21}},
          36, oxide, [](Vec3 p, double a) {
              p.y += 1.02 * std::sin(a) - .45 * std::cos(a) + .37 * std::sin(3. * a);
              return p + ring(a - pi * .5) * (.29 * std::sin(3.94 * p.y + 3 * a) + .17 * std::cos(7. * a));
          });
    constexpr double x = -4.78, z = 2.47;
    cast(b,
         {{84., x, z, .17, .17},
          {84.38, x, z, .46, .46},
          {85., x, z, .48, .48},
          {85.4, x, z, .58, .58},
          {87.8, x, z, .66, .66},
          {88.5, x, z, .86, .86},
          {88.85, x, z, 1.49, 1.49},
          {89.12, x, z, 1.68, 1.68},
          {89.27, x, z, 1.69, 1.69}},
         seam, 24);
    for (int i = 0; i < 4; i++) {
        auto grip = Vec3{x - .39, 87.94 - .46 * i, z + .54};
        b.tube(grip, grip + Vec3{.73, -.13, .08}, .26, oxide, 9, true);
        b.tube(grip, grip + Vec3{-.32, .08, -.78}, .33, oxide, 8, true);
    }
    b.tube({x + .75, 86.68, z - .48}, {x + .26, 88.13, z + .58}, .32, oxide, 9, true);
    b.tube({x, 89.24, z}, {x, 90.28, z}, .77, aged, 20, true);
    for (int i = 0; i < 20; ++i) {
        auto a = Vec3{x, 89.26, z} + ring(i * .1 * pi, 1.59);
        auto c = Vec3{x, 89.26, z} + ring((i + 1) * .1 * pi, 1.59);
        b.tube(a, a + up * .83, .045, oxide, 5);
        b.beam(a + up * .83, c + up * .83, .09, .079, edge);
        b.beam(a + up * .21, c + up * .21, .069, .067, oxide);
    }
    b.tube({x, 90.18, z}, {x, 90.53, z}, .99, aged, 20, true);
    // Gold-leaf flame with a bent tongue, lit from the balcony.
    constexpr Paint gold{0x40e3a444};
    lathe(b,
          {{90.43, x, z, .69, .69},
           {90.9, x, z, .92, .79},
           {91.41, x + .04, z, .91, .77},
           {91.95, x + .24, z, .65, .55},
           {92.38, x + .32, z, .46, .38},
           {92.69, x + .56, z, .24, .23},
           {92.99, x + .79, z, .051, .062}},
          24, gold, [](Vec3 v, double a) {
              return v + ring(a - pi * .5) * (.11 * (93. - v.y) * std::sin(6 * a + v.y * 2.));
          });
    cast(b, {{91.2, x - .5, z, .33, .28}, {91.73, x - .63, z, .18, .22}, {92.35, x - .59, z, .041, .06}},
         gold, 8);
}

void libertyHead(Builder& b) {
    cast(b,
         {{73.4, .2, 0., 2.5, 2.52},
          {74.2, .29, .15, 1.83, 1.82},
          {75.5, .4, .42, 1.24, 1.18},
          {77.2, .54, .67, 1.09, 1.19}},
         seam);
    // Back bun, swept hair and the two locks falling to the shoulders.
    bead(b, {.43, 77.9, -.44}, {2.06, 2.16, 1.9}, aged, 20);
    bead(b, {.38, 77.4, -1.94}, {1.68, 1.4, 1.13}, seam, 16);
    for (int s : {-1, 1}) {
        for (int j = 0; j < 4; j++) {
            double x = .43 + s * (1.78 - .15 * j);
            cast(b,
                 {{74.17 + .22 * j, x + s * .42, -.35 + .28 * j, .32, .37},
                  {75.92, x + s * .1, -.17 + .28 * j, .47, .53},
                  {77.1, x + s * .07, .16 + .28 * j, .41, .58},
                  {78.16, x + s * .13, .17 + .32 * j, .53, .64},
                  {79.1, x, .44 + .29 * j, .53, .78},
                  {79.86, .41 + s * .49, .58 + .25 * j, .54, .63},
                  {80.02, .41, .46 + .25 * j, .33, .37}},
                 j % 2 ? oxide : seam, 9);
        }
    }
    for (int s : {-1, 1})
        for (int j = 0; j < 4; ++j) {
            double rise = j * .15;
            cast(b,
                 {{77.17 + rise, .45 + s * (1.73 + .09 * j), 1.08 - .06 * j, .21, .36},
                  {78.13 + rise, .45 + s * (1.68 + .07 * j), 1.44 - .05 * j, .32, .32},
                  {78.62 + rise, .45 + s * 1.43, 1.8, .31, .38},
                  {78.96 + rise, .45 + s * .92, 2.08, .54, .34},
                  {79.19 + rise, .45 + s * .47, 2.14, .48, .31},
                  {79.42 + rise, .45 + s * .18, 2.01, .29, .24}},
                 j % 2 ? seam : oxide, 10);
        }
    // The chin and brow share the head loft. Recess the two eye sockets
    // on the forward side and bring out the cheeks below their outer edges.
    lathe(b,
          {{75.54, .45, 1.81, .39, .48},
           {75.72, .45, 1.43, .76, 1.04},
           {76.13, .45, 1.22, 1.12, 1.24},
           {76.58, .45, 1.11, 1.27, 1.44},
           {77., .45, 1.03, 1.41, 1.46},
           {77.37, .45, 1., 1.51, 1.44},
           {77.77, .45, .98, 1.53, 1.39},
           {78.07, .45, .99, 1.56, 1.44},
           {78.29, .45, .93, 1.57, 1.57},
           {78.8, .45, .8, 1.54, 1.58},
           {79.49, .45, .66, 1.39, 1.61},
           {80.2, .45, .5, .95, 1.2},
           {80.8, .45, .45, .33, .4}},
          40, oxide, [](Vec3 p, double a) {
              double r = std::abs(p.x - .45), t = std::abs(p.y - 77.81);
              double sockets = smooth(.12, .39, r) * (1. - smooth(.8, 1.21, r));
              p.z += std::cos(a) * (.127 - .155 * sockets * (1. - smooth(.15, .47, t)));
              return p;
          });
    for (int s : {-1, 1}) {
        auto eye = Vec3{.45 + s * .62, 77.9, 2.221};
        bead(b, eye, {.378, .172, .186}, seam, 14);
        bead(b, eye + Vec3{0., .01, .137}, {.134, .128, .071}, aged, 10);
        bead(b, eye + Vec3{.0, .336, .18}, {.52, .143, .109}, oxide, 12);
        auto lid = eye + Vec3{0., .13, .151};
        b.tube(eye + Vec3{-.34 * s, .07, .19}, lid, .046, seam, 8, true);
        b.tube(lid, eye + Vec3{.367 * s, .01, -.03}, .053, seam, 8, true);
        bead(b, {.45 + s * .22, 77.03, 2.59}, {.159, .17, .19}, seam);
        bead(b, {.45 + s * .19, 76.99, 2.72}, {.11, .067, .11}, aged);
        bead(b, {.45 + s * .17, 76.53, 2.623}, {.298, .091, .091}, oxide);
    }
    cast(b,
         {{76.91, .45, 2.56, .13, .19},
          {77.16, .45, 2.66, .24, .35},
          {77.58, .45, 2.58, .18, .31},
          {78.3, .45, 2.4, .13, .21}},
         oxide, 15);
    bead(b, {.45, 76.37, 2.65}, {.421, .115, .09}, oxide);
    bead(b, {.45, 76.45, 2.67}, {.447, .027, .051}, aged);
    // The diadem is highest at the forehead and follows the hair down
    // towards the neck. Twenty-five crown windows look out over the water.
    auto halo = [](double a, double h, double r) {
        return Vec3{.45 + r * std::sin(a), 78.52 + 1.16 * std::cos(a) + h, .28 + r * std::cos(a)};
    };
    bead(b, {.45, 79.55, .31}, {2.03, 1.25, 2.03}, seam, 20);
    for (int i = 0; i < 25; ++i) {
        double a = (i - 12.5) * .135, d = a + .135;
        auto l = halo(a, 0., 2.11), r = halo(d, 0., 2.11);
        b.quad(l, r, r + up * .77, l + up * .77, deep);
        b.beam(l, r, .28, .21, oxide);
        b.beam(l + up * .84, r + up * .84, .35, .27, edge);
        b.tube(l, l + up * .82, .066, oxide, 7);
        join(b, halo(a, .84, 2.13), halo(d, .84, 2.13), halo(d, .88, 1.41), halo(a, .88, 1.41), seam);
    }
    for (int j = -3; j <= 3; ++j) {
        double a = .538 * j;
        auto d = Vec3{std::sin(a), std::cos(a), .05};
        auto t = Vec3{std::cos(a), -std::sin(a), 0.};
        auto c = Vec3{.45, 78.83, .59} + d * 1.74;
        auto tip = c + d * (2.36 + .14 * std::abs(j));
        auto u = Vec3{0., 0., .24};
        b.triangle(c + t * .27, c + u, tip, oxide);
        b.triangle(c + u, c - t * .27, tip, seam);
        b.triangle(c - t * .27, c - u, tip, oxide);
        b.triangle(c - u, c + t * .27, tip, aged);
    }
}
} // namespace

void libertyIsland(architecture::Builder& b) {
    fortWood(b);
    pedestal(b);
    robes(b);
    tablet(b);
    torch(b);
    libertyHead(b);
}
} // namespace frog
