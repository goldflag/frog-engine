#include "city_landmarks.hpp"

#include <algorithm>
#include <iterator>

namespace frog {
namespace {
using namespace architecture;
constexpr Vec3 across{1, 0, 0}, along{0, 0, 1};
constexpr Paint limestone{0xd5c9b4}, coping{0xe2d7c3}, stone{0xbab1a1}, granite{0xa69e92}, joint{0x8a8276},
    damp{0x756f63}, tarmac{0x555358, asphalt}, walk{0xaba49a, asphalt}, stripe{0xe5dfcc},
    cast{0x384445, steel}, bronze{0x534c3b, steel}, gilt{0xdca743, steel}, gold{0xf4c566, steel},
    opal{0xffe5b7, lamp}, enamel{0xdce0dd, steel};

// Each cross section has one station along the mapped road. A curved bridge
// supplies the tangent of its centreline to keep the kerbs a fixed distance apart.
struct Road {
    double half, edge, curb, crest, fall;
    int lanes{};
    bool curved{};
    Vec3 at(double x, double z, double h = 0.) const {
        double r = z / half;
        Vec3 p{0, crest - fall * r * r + h, z};
        if (!curved)
            return p + across * x;
        double t = std::min(z, 3.) + 24.;
        double slope = -.0046 * t;
        p.x = 5.8 - .0023 * t * t + slope * std::max(0., z - 3.);
        return p + unit({1, 0, -slope}) * x;
    }
};

// Swept sections share their open ends with adjacent sections. Both faces
// of the web stay visible in the gaps between the ribs.
void web(Builder& b, Vec3 a, Vec3 c, Vec3 u, Vec3 v, double h, double k, Paint p) {
    auto d = a - up * h, e = c - up * k;
    b.quad(a - u, c - v, c + v, a + u, p);
    b.quad(d - u, d + u, e + v, e - v, p);
    b.quad(d + u, a + u, c + v, e + v, p);
    b.quad(a - u, d - u, e - v, c - v, p);
}
void rod(Builder& b, Vec3 a, Vec3 c, double width, Paint finish) {
    b.tube(a, c, width * .62, finish, 4);
}
void rib(Builder& b, Vec3 a, Vec3 c, double width, double h, double k, Paint p) {
    auto u = across * (width * .5);
    web(b, a, c, u, u, h, k, p);
}
void strip(Builder& b, const Road& road, double x, double z0, double z1, double y, double width, double depth,
           Paint p) {
    auto a = road.at(x, z0, y), c = road.at(x, z1, y);
    Vec3 u = road.at(x + width * .5, z0, y) - a, v = road.at(x + width * .5, z1, y) - c;
    if (depth == 0.)
        b.quad(a - u, c - v, c + v, a + u, p);
    else
        web(b, a, c, u, v, depth, depth, p);
}
void deck(Builder& b, const Road& r, int sections, Paint fascia, Paint pavement = walk) {
    const int lanes = r.lanes;
    double bay = 2 * r.half / sections;
    for (int i = 0; i < sections; i++) {
        double lo = -r.half + bay * i, hi = lo + bay;
        strip(b, r, 0, lo, hi, 0, 2 * r.edge, .44, tarmac);
        for (double s : {-1., 1.}) {
            strip(b, r, s * (r.edge + r.curb) * .5, lo, hi, .16, r.edge - r.curb, .19, pavement);
            strip(b, r, s * (r.curb + .095), lo, hi, .177, .19, .18, stone);
            strip(b, r, s * (r.edge - .06), lo, hi, .19, .2, .71, fascia);
            if (lanes)
                strip(b, r, s * (r.curb - .26), lo, hi, .026, .108, 0, stripe);
        }
        for (int j = 1; j < lanes; j++) {
            double x = r.curb * (2. * j / lanes - 1);
            if (j * 2 == lanes)
                strip(b, r, x, lo, hi, .025, .135, 0, stripe);
            else
                strip(b, r, x, lo + .15 * bay, lo + .58 * bay, .03, .125, 0, stripe);
        }
    }
}

// The source height grid smooths the top of the bank into the river.
// Short cheek walls fill the return from each abutment to the mapped street.
// The toes tuck under the corrected terrace in grade.bin, which can be
// several metres lower than the original heights over a bridge or a roof.
void landing(Builder& b, const Road& r, double side, double run, double level, Paint finish) {
    auto a = r.at(0, side * r.half), c = r.at(0, side * (r.half + run));
    c.y = level;
    auto u = r.at(r.edge, side * r.half) - a;
    auto v = r.at(r.edge, side * (r.half + run)) - r.at(0, side * (r.half + run));
    if (side < 0) {
        std::swap(a, c);
        std::swap(u, v);
    }
    web(b, a, c, u, v, a.y + 1, c.y + 1, finish);
    auto wall = [&](Vec3 p, Vec3 half) {
        auto h = up * (p.y + 1.);
        b.quad(p - half - h, p + half - h, p + half, p - half, finish);
    };
    wall(a, u * (-1.));
    wall(c, v);
    b.quad(a - u + up * .014, c - v + up * .014, c + v + up * .014, a + u + up * .014, tarmac);
    for (double s : {-1., 1.}) {
        double w = (r.edge - r.curb) / r.edge * .5;
        web(b, a + u * (s * (1 - w)) + up * .16, c + v * (s * (1 - w)) + up * .16, u * w, v * w, .17, .17,
            walk);
        // Low parapet returning down to the street. Stop it just short
        // of the toe where the pavement merges into the ground mesh.
        auto p = a + u * (s * (1. - .19 / r.edge)), q = c + v * (s * (1. - .19 / r.edge));
        auto d = (q - p) * .14;
        if (side < 0.)
            p = p + d;
        else
            q = q - d;
        b.beam(p + up * .29, q + up * .29, .29, .25, stone);
        b.beam(p + up * 1.15, q + up * 1.15, .113, .115, cast);
        int posts = int(run / 3.);
        for (int i = 0; i <= posts; i++) {
            auto foot = p + (q - p) * (double(i) / posts);
            rod(b, foot + up * .38, foot + up * 1.16, .081, cast);
        }
    }
    for (int i = 1; i < r.lanes; i++) {
        double lateral = r.curb * (2. * i / r.lanes - 1) / r.edge;
        auto start = a + u * lateral + up * .042, delta = c + v * lateral + up * .042 - start;
        auto w = across * .062;
        if (i * 2 == r.lanes)
            b.quad(start - w, start + delta - w, start + delta + w, start + w, stripe);
        else {
            int dashes = int(run / 5.);
            for (int j = 0; j < dashes; j++) {
                auto p = start + delta * ((j + .15) / dashes), q = start + delta * ((j + .58) / dashes);
                b.quad(p - w, q - w, q + w, p + w, stripe);
            }
        }
    }
}

// Low polygon castings for lanterns, knops and carved figures.
void casting(Builder& b, Vec3 p, double w, double h, double d, Paint paint, int count = 6) {
    auto point = [&](int i) {
        auto n = ring(i * 2 * pi / count);
        return Vec3{n.x * w * .5, 0, n.z * d * .5};
    };
    auto y = up * (h * .235);
    for (int i = 0; i < count; i++) {
        auto a = p + point(i), c = p + point(i + 1);
        b.quad(a - y, c - y, c + y, a + y, paint);
        b.triangle(a + y, c + y, p + up * (h * .5), paint);
        b.triangle(c - y, a - y, p - up * (h * .5), paint);
    }
}
void globe(Builder& b, Vec3 center, double w, Paint finish) {
    casting(b, center, w, w * 1.32, w, opal, 6);
    b.meshes.back().lights.push_back({b.origin + b.rotate(center), false});
    b.taper(center + up * (w * .36), center + up * (w * .75), w * .96, w * .96, w * .21, w * .21, finish);
    b.tube(center - up * (w * .68), center - up * (w * .4), w * .26, finish, 6);
    b.box(center + up * (w * .79), w * .13, w * .32, w * .13, gilt);
}
void standard(Builder& b, Vec3 foot, double height, Paint p) {
    auto head = foot + up * height;
    b.taper(foot, foot + up * .78, .44, .44, .32, .32, p);
    b.tube(foot + up * .69, head, .093, p, 7);
    for (double h : {.77, height - .31, height - .12})
        b.tube(foot + up * h, foot + up * (h + .11), .161, h == height - .31 ? gilt : p, 6);
}
void streetLight(Builder& b, Vec3 foot, double h, double arm, Paint p) {
    auto head = foot + up * h;
    b.tube(foot, foot + up * .56, .14, p, 7);
    b.tube(foot + up * .53, head, .082, p, 6);
    for (double s : {-1., 1.}) {
        auto tip = head + across * (arm * s);
        rod(b, head - up * .38, tip - up * .08, .083, p);
        b.box(tip - up * .095, .94, .16, .34, p);
        b.box(tip - up * .176, .82, .042, .31, opal);
    }
}
void fence(Builder& b, const Road& r, double side, int bays, Paint p, int bars = 4) {
    double x = side * (r.edge - .14), step = r.half * 2 / bays;
    for (int i = 0; i < bays; i++) {
        double z = i * step - r.half;
        strip(b, r, x, z, z + step, 1.27, .13, .105, p);
        strip(b, r, x, z, z + step, .385, .075, .095, p);
        b.box(r.at(x, z, .72), .11, 1.14, .11, p);
        for (int j = 1; j <= bars; j++) {
            auto q = r.at(x, z + step * j / (bars + 1), .777);
            b.panel(q, along * (-side * .026), up * .432, p);
        }
    }
}
void block(Builder& b, Vec3 center, double w, double d, double bottom, double top, Paint paint) {
    b.box(center + up * ((bottom + top) * .5), w, top - bottom, d, paint);
}
// Round-ended granite piers. The horizontal courses have darker joints
// and tide staining below the first dry course.
void pierCourse(Builder& b, double z, double halfWidth, double radius, double low, double high, Paint p) {
    auto y = up * (high - low);
    for (double s : {-1., 1.}) {
        auto o = Vec3{s * halfWidth, low, z};
        auto offset = [&](int i) { return ring((i / 8. - .5) * pi, radius) * s; };
        for (int i = 0; i < 8; i++) {
            auto a = o + offset(i), c = o + offset(i + 1);
            b.quad(a, c, c + y, a + y, p);
            b.triangle(o + y, a + y, c + y, p);
        }
        auto a = o + offset(8), c = a - across * (2 * s * halfWidth);
        b.quad(a, c, c + y, a + y, p);
    }
    b.panel({0, high, z}, along * radius, across * halfWidth, p);
}
void pierStone(Builder& b, double z, double edge, double r, double top) {
    double width = edge - r + .37;
    pierCourse(b, z, width, r + .1, -3., .64, damp);
    constexpr Paint courses[]{{0x938d83}, {0xaaa295}, {0xb5ab9e}, {0xb8b1a4}};
    for (int i = 0; i < 4; i++) {
        double a = .64 + (top - .94) * i * .25, h = (top - .94) * .25;
        pierCourse(b, z, width, r, a, a + h, courses[i]);
        // Half-lap joints on both faces. Keep the narrow mortar line
        // inset at the turn into the rounded cutwaters.
        for (double s : {-1., 1.}) {
            for (double x = -width + 1.35 * (1 + i % 2); x < width; x += 2.7)
                b.panel({x, a + h * .5, z + s * (r + .008)}, across * (s * .012), up * (h * .49), joint);
        }
    }
    pierCourse(b, z, width, r + .16, top - .30, top - .21, joint);
    pierCourse(b, z, width, r + .21, top - .21, top + .07, limestone);
}

// Iéna's four limestone groups face
// diagonally inwards. On Alexandre III the wings fan out against the sky.
enum class Group { Trainer, Pegasus, Rider };
void horse(Builder& b, Vec3 p, Vec3 f, Group group) {
    bool winged = group == Group::Pegasus;
    Paint color = winged ? gilt : limestone, light = winged ? gold : coping;
    if (group == Group::Rider) {
        color = {0x41514c, steel};
        light = {0x697b70, steel};
    }
    Vec3 x = cross(up, f);
    auto at = [&](double u, double y, double v) { return p + x * u + up * y + f * v; };
    auto haunch = at(0, 1.46, -.78), shoulder = at(0, 1.94, .57), poll = at(0, 2.92, 1.03);
    casting(b, haunch, 1.18, 1.35, 1.16, color, 8);
    rod(b, haunch, shoulder, 1.03, color);
    casting(b, shoulder, 1.06, 1.28, 1.12, color);
    rod(b, shoulder, poll, .65, color);
    casting(b, poll, .63, .78, .69, color);
    rod(b, poll, at(0, 2.59, 1.65), .45, light);
    rod(b, haunch, at(0, .98, -1.49), .35, color);
    rod(b, at(0, .98, -1.49), at(0, .47, -1.31), .28, color);
    for (double s : {-1., 1.}) {
        auto hock = at(s * .31, .87, -1.06 + s * .21), knee = at(s * .33, 1.74 + s * .41, 1.28);
        rod(b, haunch + x * (s * .29), hock, .33, color);
        rod(b, hock, at(s * .32, -.04, -.93 + s * .32), .21, light);
        rod(b, shoulder + x * (s * .26), knee, .27, color);
        rod(b, knee, at(s * .37, .78 + s * .57, 1.41), .19, light);
        rod(b, poll + x * (s * .17), at(s * .2, 3.39, 1.12), .127, color);
        if (winged) {
            for (int feather = 0; feather < 6; feather++) {
                auto root = at(s * .4, 1.88, .45 - feather * .14);
                b.taper(root, at(s * (1.55 - .09 * feather), 4.52 - .31 * feather, -1.35 - feather * .22),
                        .33, .38, .065, .16, feather % 2 ? light : color);
            }
        }
    }
    if (group == Group::Rider) {
        auto waist = at(0, 2.41, -.11), chest = at(.08, 3.49, -.27);
        rod(b, waist, chest, .66, color);
        casting(b, chest + up * .41, .53, .68, .53, light);
        rod(b, chest, at(-.58, 4.52, -.44), .23, light);
        rod(b, chest, at(.39, 2.81, .87), .22, color);
        for (double s : {-1., 1.}) {
            auto knee = at(s * .66, 1.96, .33);
            rod(b, waist, knee, .42, color);
            rod(b, knee, at(s * .71, 1.12, .21), .26, color);
        }
        b.taper(at(0, 2.06, -1.98), chest, 1.31, .48, .73, .42, color);
        return;
    }
    auto hip = at(.69, 1.24, .07), neck = at(.66, 2.38, -.08);
    b.taper(at(.67, .19, .03), hip, .85, .76, .61, .54, color);
    rod(b, hip, neck, .63, color);
    casting(b, neck + up * .28, .49, .69, .5, light);
    rod(b, neck, at(.21, 2.72, .84), .21, light);
    rod(b, neck, at(.98, winged ? 3.42 : 1.45, -.52), .23, color);
}
void eagle(Builder& b, Vec3 center, double side) {
    auto front = across * side;
    casting(b, center, .54, 1.91, 1.16, granite);
    casting(b, center + up * .77 + front * .13, .51, .58, .61, coping);
    for (double s : {-1., 1.}) {
        for (int i = 0; i < 5; i++) {
            auto root = center + up * (.68 - .115 * i) + along * (.43 * s);
            auto tip = center + up * (.62 - .18 * i) + along * ((2.23 - i * .17) * s) + front * .11;
            rod(b, root, tip, .18, i % 2 ? limestone : stone);
        }
        rod(b, center + front * .22, center + front * .12 + along * (s * .68) - up * .82, .26, stone);
    }
}
void iena(Builder& b) {
    constexpr Road r{78., 17.7, 11.8, 9.56, 1.56};
    deck(b, r, 30, limestone);
    // The pedestrian strip separates the service lanes close to the kerbs.
    for (int i = -15; i < 15; i++) {
        double z = i * 5.2;
        strip(b, r, .87, z, z + 5.2, .03, 11.81, 0, {0x928c82, asphalt});
        for (double s : {-1., 1.}) {
            strip(b, r, .87 + s * 5.94, z, z + 5.2, .11, .22, .12, stone);
            strip(b, r, .87 + s * 8.15, z + .41, z + 2.68, .021, .1, 0, stripe);
            auto post = r.at(.87 + s * 5.93, z + .1, .11);
            b.tube(post, post + up * .75, .072, cast, 6);
            b.tube(post + up * .71, post + up * .79, .081, enamel, 6, true);
        }
    }
    // The intrados is a circular segment, with a 28 m chord and a 3.30 m rise.
    constexpr double radius = (14. * 14. + 3.3 * 3.3) / (2 * 3.3);
    for (int i = -2; i <= 2; i++) {
        double z = i * 31.;
        auto soffit = [&](double t) {
            return r.at(0, z + t, -1.66 + std::sqrt(radius * radius - t * t) - radius);
        };
        constexpr int pieces = 32;
        for (int j = 0; j < pieces; j++) {
            double t = 28. * j / pieces - 14.;
            auto a = soffit(t), c = soffit(t + 28. / pieces);
            auto u = across * (r.edge - .22);
            b.quad(a - u, a + u, c + u, c - u, stone);
            for (double s : {-1., 1.}) {
                auto p = a + u * s, q = c + u * s;
                auto edge = [&](Vec3 base) { return r.at(base.x, base.z, -.41); };
                auto v = (q - p) * (.019 * s);
                auto top = edge(p), end = edge(q);
                if (s > 0)
                    b.quad(p, top, end, q, limestone);
                else
                    b.quad(p, q, end, top, limestone);
                // Radial joints fan out into the ashlar facing.
                auto dy = std::min(1.47, top.y - p.y - .08);
                auto foot = p + across * (s * .015);
                auto cap = foot + Vec3{0, dy, t * dy / radius};
                b.quad(foot, cap, cap + v, foot + v, joint);
            }
        }
    }
    for (double z : {-46.5, -15.5, 15.5, 46.5}) {
        double y = r.at(0, z).y;
        pierStone(b, z, r.edge, 1.52, y - 4.91);
        block(b, along * z, 2 * r.edge - .47, 3., y - 5., y - .4, limestone);
        for (double s : {-1., 1.}) {
            eagle(b, r.at(s * (r.edge - .12), z, -2.51), s);
            for (double dz : {-2.13, 2.13})
                b.box(r.at(s * (r.edge + .08), z + dz, -.7), .17, .15, .37, opal);
        }
    }
    for (double s : {-1., 1.}) {
        block(b, along * (s * 78.), 35.32, 4., -2., 7.67, limestone);
        landing(b, r, s, 29., s < 0 ? 3.51 : 4.1, stone);
        for (double end : {-1., 1.}) {
            Vec3 p = r.at(16. * s, 76.6 * end, .18);
            block(b, p, 3.82, 4.15, 0, .34, stone);
            b.taper(p + up * .34, p + up * 3.63, 3.37, 3.77, 3.16, 3.41, limestone);
            block(b, p, 3.7, 3.96, 3.61, 3.97, coping);
            horse(b, p + up * 3.95, unit({-s, 0, -end}), Group::Trainer);
        }
        for (int i = 0; i < 30; i++) {
            double z = i * 5.2 - r.half;
            strip(b, r, s * 17.35, z, z + 5.2, 1.08, .51, .96, stone);
            strip(b, r, s * 17.35, z, z + 5.2, 1.21, .64, .16, coping);
            strip(b, r, s * 17.66, z, z + 5.2, .08, .42, .35, limestone);
            strip(b, r, s * 17.61, z, z + 5.2, -.27, .28, .46, joint);
            for (int k = 0; k < 6; k++) {
                auto q = r.at(s * 17.68, z + (k + .5) * 5.2 / 6., -.54);
                b.taper(q - up * .26, q + up * .28, .29, .28, .52, .38, limestone);
            }
            for (double dz : {0., 2.6})
                b.box(r.at(s * 17.35, z + dz, .63), .545, .92, .023, joint);
        }
        for (int i = -4; i <= 4; i++) {
            auto foot = r.at(s * 16.68, i * 16., .14);
            standard(b, foot, 5.89, cast);
            globe(b, foot + up * 6.13, .48, cast);
        }
    }
}

// A masonry passage under a riverside approach, open at both ends.
void underpass(Builder& b, Vec3 center, double half, double width, double spring, double rise, double top) {
    auto u = across * (width * .5);
    auto curve = [&](int i) {
        auto a = pi * i / 18;
        return center + Vec3{0, spring + std::sin(a) * rise, -half * std::cos(a)};
    };
    for (int i = 0; i < 18; i++) {
        auto a = curve(i), c = curve(i + 1);
        b.quad(a - u, a + u, c + u, c - u, granite);
        for (double s : {-1., 1.}) {
            auto p = (s > 0 ? a : c) + u * s, q = (s > 0 ? c : a) + u * s;
            auto high = [&](Vec3 t) { return Vec3{t.x, top, t.z}; };
            b.quad(p, high(p), high(q), q, limestone);
            auto offset = across * (s * .028);
            b.quad(p + offset, p + offset + up * .48, q + offset + up * .48, q + offset,
                   i % 2 ? stone : coping);
        }
    }
}
constexpr Paint pearl{0xc3c7c7, steel}, patina{0x44514c, steel};

void parisLamp(Builder& b, Vec3 p, bool tall) {
    block(b, p, 1.1, 1.1, 0, 1.16, limestone);
    block(b, p, 1.25, 1.25, 1.16, 1.33, coping);
    double h = tall ? 5.0 : 2.33;
    standard(b, p + up * 1.33, h, bronze);
    auto hub = p + up * (h + 1.27);
    int arms = tall ? 4 : 2;
    for (int i = 0; i < arms; i++) {
        auto branch = ring(i * 2 * pi / arms + pi * .5, tall ? .67 : .48);
        rod(b, hub - up * .43, hub + branch, .105, bronze);
        globe(b, hub + branch + up * .26, tall ? .55 : .48, bronze);
    }
    b.tube(hub, hub + up * .82, .089, bronze, 6);
    globe(b, hub + up * 1.06, tall ? .71 : .61, bronze);
}

void pylon(Builder& b, Vec3 p, double side, double end) {
    block(b, p, 6.7, 6.6, 0, .58, granite);
    block(b, p, 6.2, 6.1, .55, 3.05, limestone);
    block(b, p, 6.56, 6.55, 3., 3.34, coping);
    b.taper(p + up * 3.34, p + up * 14.45, 4.72, 4.72, 4.19, 4.19, limestone);
    for (double s : {-1., 1.}) {
        for (double t : {-1., 1.}) {
            auto low = p + Vec3{2.13 * s, 3.31, 2.13 * t}, cap = p + Vec3{1.89 * s, 14.47, 1.89 * t};
            b.taper(low, cap, .7, .7, .67, .67, coping);
            casting(b, cap + up * .35, 1.4, 1.5, 1.4, stone);
        }
        auto relief = p + Vec3{2.35 * s, 13.3, 0};
        casting(b, relief, 1.12, 2.03, 2.44, stone, 8);
        casting(b, relief + across * (s * .33), .74, 1.44, 1.08, coping, 8);
    }
    for (int i = 0; i < 5; i++) {
        double w = 5.14 + .31 * (i % 3);
        block(b, p, w, w, 14.4 + i * .32, 14.72 + i * .32, i % 2 ? stone : coping);
    }
    block(b, p, 4.52, 4.52, 16., 17., stone);
    // Narrow stone courses and a recessed bronze tablet on each face.
    for (int i = 1; i <= 9; ++i) {
        double h = 3.34 + i * 1.11, w = 4.74 - (h - 3.34) * .0477;
        block(b, p, w, w, h, h + .026, stone);
    }
    for (double s : {-1., 1.}) {
        auto plaque = p + Vec3{s * 2.27, 6.01, 0};
        b.box(plaque, .19, 2.17, 2.11, stone);
        b.box(plaque + across * (s * .089), .12, 1.89, 1.87, bronze);
        for (double z : {-.65, .65})
            for (double y : {-.7, .7})
                b.box(plaque + Vec3{s * .17, y, z}, .059, .081, .081, gilt);
        b.box(plaque + across * (s * .176), .046, .097, 1.23, gilt);
    }
    auto n = p + across * (-side * 3.05);
    casting(b, n + up * 3., 2.55, 4.94, 2.97, limestone);
    casting(b, n + up * 5.12, 1.35, 1.64, 1.36, coping);
    for (double e : {-1., 1.}) {
        auto knee = n + Vec3{-side * 1.28, 2.9, e * .64};
        rod(b, n + up * 2.8, knee, .86, limestone);
        rod(b, knee, knee - up * 2.34, .64, coping);
        rod(b, n + up * 4.36, knee + along * e, .59, limestone);
    }
    horse(b, p + up * 17., unit({-side * .8, 0, -end}), Group::Pegasus);
}

void alexandre(Builder& b) {
    constexpr Road r{80., 20., 10., 10.21, 1.48, 6};
    deck(b, r, 40, pearl);
    constexpr double half = 53.5;
    auto arch = [](double x, double z) {
        double t = z / half;
        return Vec3{x, 9.14 - (107. / 17.) * t * t, z};
    };
    // Fifteen cast steel ribs. The outer two carry the gilded ornaments.
    for (int j = 0; j < 15; j++) {
        double x = (j - 7) * 2.79;
        bool edge = j == 0 || j == 14;
        int steps = edge ? 40 : 16;
        for (int i = 0; i < steps; i++) {
            double z = half * (2. * i / steps - 1), next = z + 107. / steps;
            auto a = arch(x, z), c = arch(x, next);
            rib(b, a, c, edge ? .83 : .48, 1.13, 1.13, edge ? pearl : iron);
            if (edge) {
                rib(b, a + up * .08, c + up * .08, .97, .15, .15, enamel);
                rib(b, a - up * 1.05, c - up * 1.05, 1.02, .18, .18, pearl);
                double s = x > 0 ? 1. : -1.;
                auto bolt = (a + c) * .5 + Vec3{.44 * s, -.5, 0};
                casting(b, bolt, .32, .34, .35, gilt);
            }
            if (i % (edge ? 2 : 1) == 0 && std::abs(z) > 4.) {
                double h = r.at(x, z).y - .42 - a.y;
                b.box(a + up * (h * .5), .46, h + .14, .37, edge ? pearl : iron);
                if (edge)
                    casting(b, a + up * .16, .69, .4, .68, gilt);
            }
        }
    }
    for (double s : {-1., 1.}) {
        // Volutes and hanging garlands span the open spandrels. Beside
        // them the paired Nymphs project past the rail at the crown.
        for (int j = -10; j < 10; j++) {
            auto knot = [&](int i) {
                double z = (j + i / 4.) * 5.35;
                double sag = std::min(1., std::abs(z) / 25.);
                return r.at(20.11 * s, z, -.45 - .93 * sag * std::sin(pi * i / 4));
            };
            for (int i = 0; i < 4; i++)
                rod(b, knot(i), knot(i + 1), .31, pearl);
            casting(b, knot(0), .43, .6, .58, gilt);
        }
        auto seal = r.at(s * 20.19, 0, .27);
        casting(b, seal, 1.03, 2.7, 2.79, bronze, 9);
        casting(b, seal + across * (s * .47), .78, 1.91, 2.13, gilt, 8);
        for (double e : {-1., 1.}) {
            auto hip = seal + along * (e * 2.81), head = hip + Vec3{.41 * s, 1.51, -e * .56};
            casting(b, hip, 1.22, 1.02, 1.41, patina);
            auto shoulder = head - up * .46;
            rod(b, hip, shoulder, .86, patina);
            casting(b, shoulder, 1., 1.04, 1.34, bronze);
            rod(b, shoulder, seal + Vec3{.49 * s, 1.02, .65 * e}, .29, bronze);
            casting(b, head, .65, .85, .65, bronze);
            rod(b, hip, hip + Vec3{.43 * s, -1.39, 1.02 * e}, .5, patina);
            rod(b, head - up * .48, head + along * (1.8 * e), .25, bronze);
            casting(b, head + along * (1.8 * e), .32, .86, .32, gold);
            for (int i = 0; i < 5; i++) {
                auto root = seal + Vec3{.42 * s, .53, .25 * e};
                auto tip = root + Vec3{-.27 * s, 1.78 - .26 * i, (.16 + i * .35) * e};
                rod(b, root, tip, .28, patina);
                casting(b, seal + Vec3{.79 * s, .73 - .33 * i, .79 * e}, .24, .4, .46, gold);
            }
        }
        for (int i = -14; i < 14; i++) {
            double z = i * 4.;
            strip(b, r, s * 19.73, z, z + 4., .49, .57, .33, pearl);
            strip(b, r, s * 19.73, z, z + 4., 1.28, .53, .18, limestone);
            strip(b, r, s * 19.73, z, z + 4., 1.36, .49, .08, bronze);
            for (int j = 0; j < 8; j++) {
                auto p = r.at(s * 19.73, z + (j + .5) * .5, .48);
                auto section = [&](double h, double w) { return p + up * h + along * (w * s); };
                b.quad(section(0, .118), section(0, -.118), section(.38, -.172), section(.38, .172), pearl);
                b.quad(section(.38, .172), section(.38, -.172), section(.68, -.088), section(.68, .088),
                       pearl);
                b.panel(p + up * .34, across * (.111 * s), up * .34, pearl);
            }
        }
        for (int i = -7; i < 7; i++)
            parisLamp(b, r.at(s * 19.57, (i + .5) * 8., .14), false);
        for (double end : {-1., 1.}) {
            // Candelabra stand on the bridge. The pylons sit farther out on the banks.
            parisLamp(b, r.at(15.4 * s, 51. * end, .14), true);
        }
        auto end = along * s;
        block(b, end * 57.6, 45., 8.7, -3., 8.85, limestone);
        for (double side : {-1., 1.}) {
            auto q = end * 59.67 + across * (side * 24.98);
            block(b, q, 7.69, 4.52, -2., 8.81, limestone);
            block(b, q, 8.11, 4.84, 1.13, 1.6, stone);
            block(b, q, 8.27, 4.97, 8.73, 9.31, coping);
        }
        block(b, end * 57.6, 45.7, 9.05, -2.7, 1.15, granite);
        block(b, end * 57.6, 45.58, 9.01, 1.16, 1.62, stone);
        block(b, end * 57.6, 45.34, 8.9, 8.83, 9.24, coping);
        underpass(b, end * 67.45, 5.5, 57.53, 5.31, 2.23, 8.88);
        block(b, end * 76.45, 57.56, 7.13, -2., 8.56, limestone);
        for (double side : {-1., 1.}) {
            auto q = end * 70.88 + across * (side * 24.37);
            block(b, q, 8.87, 18.22, 8.47, 9.31, limestone);
            block(b, q, 9.06, 18.61, 9.21, 9.43, coping);
            // Low side walls continue over the quayside walk.
            for (int j = 0; j < 5; j++) {
                auto base = end * (59.7 + j * 4.64) + across * (side * 28.43);
                block(b, base, .67, .72, 9.29, 10.42, stone);
                block(b, base, .77, .79, 10.42, 10.57, coping);
                if (j < 4)
                    block(b, base + end * 2.32, .46, 4.08, 9.34, 10.13, limestone);
            }
        }
        landing(b, r, s, 36., s < 0 ? 4.77 : 3.68, stone);
    }
    // Zoom 14 includes separate 17 m point footprints at all four corners.
    // Both pairs are staggered because the axis crosses the banks obliquely.
    for (auto p :
         {Vec3{23.1, 9.42, -67.2}, Vec3{-25.6, 9.42, -61.7}, Vec3{-24.6, 9.42, 69.5}, Vec3{24., 9.42, 64.7}})
        pylon(b, p, std::copysign(1., p.x), std::copysign(1., p.z));
}

// Diebolt's Zouave, standing on the cutwater on the upstream side.
void zouave(Builder& b, Vec3 p) {
    constexpr Paint coat{0x87897b}, fold{0x666e62}, face{0xb5b5a4};
    b.taper(p, p + up * 3.51, 2.83, 2.39, 1.68, 1.44, stone);
    auto at = [&](double x, double y, double z) { return p + Vec3{x, y, z}; };
    for (double s : {-1., 1.}) {
        auto knee = at(.99 + .19 * s, 1.35, .44 * s);
        rod(b, at(1.16 + .4 * s, .04, .51 * s), knee, .54, fold);
        b.taper(knee - up * .39, at(.96, 2.99, .4 * s), .79, .62, 1.06, .9, coat);
        b.box(at(1.32 + .42 * s, .11, s * .54), 1.08, .27, .49, fold);
    }
    b.taper(at(.89, 2.89, 0), at(.74, 4.76, 0), 1.31, 1.41, 1.18, 1.84, coat);
    casting(b, at(.83, 5.22, 0), .91, 1.2, .87, face, 7);
    b.tube(at(.87, 5.44, 0), at(.83, 5.91, 0), .49, coat, 8, true);
    rod(b, at(.88, 4.59, .8), at(1.38, 3.91, 1.1), .51, coat);
    rod(b, at(1.38, 3.91, 1.1), at(1.62, 4.81, .42), .39, coat);
    rod(b, at(.72, 4.55, -.85), at(.54, 3.11, -1.06), .52, coat);
    for (double z : {-.52, -.27, .0, .37, .6})
        rod(b, at(1.42, 2.92, z), at(1.3, 1.17, z * 1.46), .095, stone);
}
void alma(Builder& b) {
    constexpr Road r{71.25, 21., 15., 10.1, 2.08, 8};
    constexpr Paint green{0x709491, steel}, soffit{0x506362, steel};
    deck(b, r, 24, green);
    constexpr double pierZ = -39.25;
    // Two independent half-decks, each borne on two welded box girders.
    for (double s : {-1., 1.}) {
        for (double x : {4.37, 16.39}) {
            auto height = [](double z) {
                double t = std::min(1., std::abs(z - pierZ) / (z < pierZ ? 32. : 55.));
                return 1.97 + 2.56 * (1. - t) * (1. - t);
            };
            x *= s;
            for (int i = 0; i < 36; i++) {
                double z = (i - 18) * r.half / 18., next = z + r.half / 18.;
                auto a = r.at(x, z, -.39), c = r.at(x, next, -.39);
                auto p = std::abs(x) > 10 ? green : soffit;
                rib(b, a, c, 5.66, height(z), height(next), p);
                rib(b, a - up * height(z), c - up * height(next), 5.89, .12, .12, soffit);
                if (i % 2 == 0) {
                    auto brace = r.at(x, z, -.47);
                    b.box(brace - up * (height(z) * .48), 5.73, height(z) * .98, .103, soffit);
                }
            }
            auto p = Vec3{x, 0, pierZ};
            b.taper(p - up * 1.35, p + up * 4.11, 8.4, 7.8, 7.11, 5.8, stone);
            block(b, p, 8.17, 7.36, -.36, .63, damp);
            block(b, p, 6.44, 4.26, 4.11, 4.47, granite);
            for (double k : {-1., 1.})
                block(b, p + along * (k * 1.57), 5.2, .68, 4.43, 4.67, cast);
        }
        auto q = along * (s * 68.);
        block(b, q, 42.53, 6.6, -3., 6.2, stone);
        block(b, q, 43., 6.9, 6.18, 6.67, coping);
        block(b, q, 42., 6.57, 6.64, 7.79, limestone);
        landing(b, r, s, 33., s > 0 ? 3.87 : 3.48, stone);
        fence(b, r, s, 50, green, 8);
    }
    for (int i = -12; i < 12; i++) {
        double z = i * r.half / 12., end = z + r.half / 12.;
        strip(b, r, 0, z, end, .145, 2., .15, stone);
        for (double s : {-1., 1.}) {
            strip(b, r, s * 13.57, z, end, .039, 1.95, 0, {0x807a73, asphalt});
            strip(b, r, s * 12.4, z, end, .062, .34, .087, stone);
            strip(b, r, s * 20.61, z, end, -.48, .27, .23, soffit);
            auto beam = r.at(s * 10.42, z, -.59);
            b.box(beam, 20.76, .39, .28, soffit);
        }
    }
    auto base = Vec3{21.94, 0, pierZ};
    block(b, base, 5.15, 6.65, -1., 1.06, damp);
    block(b, base, 5.27, 6.78, 1.04, 1.41, stone);
    zouave(b, base + up * 1.4);
    for (int i = -2; i <= 2; i++)
        streetLight(b, r.at(0, i * 29., .12), 8.8, 3.67, cast);
}

// Westminster. The masonry cutwaters carry narrow octagonal dies, each
// surmounted by a three-light Tudor lantern with a gilded finial.
constexpr Paint sage{0x77a990, steel}, bottle{0x386856, steel}, verdigris{0x547f6c, steel};
void lantern(Builder& b, Vec3 p) {
    b.tube(p - up * .46, p + up * .28, .264, opal, 8);
    b.meshes.back().lights.push_back({b.origin + b.rotate(p), false});
    for (int i = 0; i < 8; i++) {
        auto offset = ring(i * pi / 4., .264);
        rod(b, p + offset - up * .46, p + offset + up * .29, .025, bottle);
    }
    b.tube(p - up * .52, p - up * .42, .274, bottle, 8, true);
    b.tube(p + up * .26, p + up * .34, .329, cast, 8, true);
    b.taper(p + up * .33, p + up * .58, .51, .51, .08, .08, bottle);
    casting(b, p + up * .62, .12, .33, .12, gold);
}
void westLight(Builder& b, Vec3 p) {
    standard(b, p, 2.75, bottle);
    auto y = p + up * 2.66;
    for (double s : {-1., 1.}) {
        auto tip = y + along * (s * .94) + up * .73;
        rod(b, y, tip, .109, bottle);
        rod(b, tip, y + up * 1.31, .089, bottle);
        lantern(b, tip + up * .49);
    }
    b.tube(y + up * .695 - across * .033, y + up * .695 + across * .033, .252, gilt, 12, true);
    lantern(b, y + up * 1.77);
}
void shield(Builder& b, Vec3 p, double side, bool blue) {
    auto a = p + across * (side * .03);
    auto badge = [&](Vec3 q, double r, Paint color) {
        auto top = q + up * (r * .72);
        b.taper(q - up * (r * .8), q - up * .07, .096, r * .41, .146, r * 1.12, color);
        b.box((top + q - up * .07) * .5, .136, r * .72 + .07, r * 1.12, color);
    };
    badge(a, .779, gilt);
    auto q = a + across * (side * .069);
    badge(q, .647, blue ? Paint{0x315983, steel} : Paint{0xab4039, steel});
    b.box(q + across * (side * .077), .04, .116, .71, gold);
    b.box(q + across * (side * .077), .04, .88, .092, gold);
}
void westminster(Builder& b) {
    constexpr Road r{125., 13., 8.69, 11.04, 2.4, 4};
    deck(b, r, 50, sage);
    // Centre lines of the six granite piers rounded from the river polygons.
    constexpr double support[]{-124.75, -92.35, -57.64, -19.63, 20.15, 58.14, 93.28, 125.5};
    for (int j = 0; j < 7; j++) {
        double lo = support[j] + 1.71, hi = support[j + 1] - 1.71;
        double half = .5 * (hi - lo), mid = .5 * (hi + lo);
        auto ribTop = [&](double x, int i) {
            double t = i / 10. - 1.;
            return r.at(x, mid + half * t, -.79 - .0153 * half * half * t * t);
        };
        for (int k = -3; k <= 3; k++) {
            double x = k * 4.17;
            bool edge = std::abs(k) == 3;
            int stride = edge ? 1 : 2;
            for (int i = 0; i < 20; i += stride) {
                auto a = ribTop(x, i), c = ribTop(x, i + stride);
                rib(b, a, c, edge ? .78 : .43, 1.15, 1.15, edge ? sage : verdigris);
                rib(b, a - up * 1.07, c - up * 1.07, edge ? .96 : .68, .18, .18, edge ? verdigris : bottle);
                if (edge)
                    rib(b, a + up * .065, c + up * .065, .87, .14, .14, sage);
                if (!edge) {
                    rod(b, a, r.at(a.x, a.z, -.41), .3, verdigris);
                    if (k == 0)
                        b.box(a - up * .19, 24.53, .3, .32, bottle);
                }
            }
            if (!edge)
                continue;
            double s = k / 3.;
            for (double end : {-1., 1.}) {
                double z = mid + end * (half - .21);
                auto corner = ribTop(x, end < 0 ? 0 : 20);
                b.box(r.at(x, z, -.365), .86, .61, .63, sage);
                // Quatrefoil openings, getting smaller towards the crown.
                for (int l = 0; l < 3; l++) {
                    double station = z - end * half * (.123 + .152 * l);
                    double radius = half * (.073 - .022 * l);
                    auto hub = r.at(s * 12.79, station, -.65 - radius);
                    auto petal = [&](int i) {
                        double t = i * pi / 8;
                        double w = radius * (.833 + .167 * std::cos(4 * t));
                        return hub + along * (std::sin(t) * w) + up * (std::cos(t) * w);
                    };
                    for (int i = 0; i < 16; i++) {
                        auto a = petal(i), c = petal(i + 1);
                        auto p = hub + (a - hub) * 1.16, q = hub + (c - hub) * 1.16;
                        if (s > 0)
                            b.quad(a, p, q, c, sage);
                        else
                            b.quad(a, c, q, p, sage);
                    }
                    if (l == 0)
                        shield(b, hub, s, end < 0);
                    rod(b, hub + up * radius, r.at(hub.x, station, -.41), .136, verdigris);
                }
                rod(b, corner, r.at(x, z, -.62), .37, verdigris);
            }
        }
    }
    for (int j = 1; j < 7; j++) {
        double z = support[j];
        pierStone(b, z, 13., 1.77, 4.15);
        auto grade = r.at(0, z).y;
        block(b, along * z, 25.47, 3.53, 4., grade - .36, granite);
        for (double s : {-1., 1.}) {
            auto p = r.at(12.91 * s, z);
            auto q = Vec3{p.x, 0, p.z};
            b.tube(q + up * 3.58, p + up * 1.29, 1., stone, 8, true);
            for (double h : {4.19, grade - 1.22, grade + 1.26}) {
                b.tube(q + up * h, q + up * (h + .19), 1.11, joint, 8, true);
                b.tube(q + up * (h + .18), q + up * (h + .27), 1.15, granite, 8, true);
            }
            westLight(b, p + up * 1.52);
        }
    }
    for (double s : {-1., 1.}) {
        auto q = along * (124.4 * s);
        block(b, q, 27.1, 5.52, -2., 8.35, stone);
        landing(b, r, s, 17., 8.13, granite);
        for (int i = -25; i < 25; i++) {
            double z = 5. * i;
            auto trim = [&](double x, double y, double width, double depth, Paint paint) {
                strip(b, r, x * s, z, z + 5., y, width, depth, paint);
            };
            trim(7.66, .031, 1.83, 0, {0x747b79, asphalt});
            trim(6.62, .136, .36, .14, stone);
            trim(12.88, 1.37, .32, .17, sage);
            trim(12.89, .52, .27, .37, sage);
            trim(12.99, -.16, .26, .19, bottle);
            trim(12.85, -.44, .48, .21, verdigris);
            auto o = r.at(s * 12.87, z, .84);
            b.box(o, .29, 1.09, .21, sage);
            for (int j = 0; j < 7; j++) {
                auto p = r.at(s * 12.87, z + (j + .5) * 5 / 7., .86);
                for (double e : {-1., 1.}) {
                    auto elbow = p + along * (.32 * e);
                    auto w = along * (s * .074);
                    for (double k : {-1., 1.}) {
                        auto tip = p + up * (k * .375);
                        auto a = k > 0 ? elbow : tip, c = k > 0 ? tip : elbow;
                        b.quad(a + w, a - w, c - w, c + w, sage);
                    }
                }
                if (j % 2 == 0)
                    b.panel(p - up * 1.118 + across * (s * .26), along * (-s * .073), up * .077, gilt);
            }
        }
    }
}

// Chuo Ohashi follows a curve from Shinkawa. The offset pier carries two
// lookout balconies and a single pale fork, with eight stays in each fan.
void chuo(Builder& b) {
    constexpr Road r{104.5, 12.5, 5.5, 10.31, 3.96, 2, true};
    constexpr double station = -32.65;
    constexpr Paint porcelain{0xe7e6dd, steel}, rail{0x747d7d, steel}, cable{0x56616c, steel};
    deck(b, r, 48, enamel, {0xb6a28e, asphalt});
    auto origin = r.at(0, station);
    auto base = origin - up * origin.y;
    b.taper(base - up * 3., base + up * 6.49, 29.1, 10.85, 25.21, 7.76, granite);
    block(b, base, 29.37, 11.1, -2., 1.14, damp);
    block(b, base, 28.15, 8.3, 6.49, 7.49, stone);
    block(b, base, 27.61, 7.79, 7.49, 8.16, joint);
    for (double side : {-1., 1.}) {
        auto offset = across * side;
        auto foot = origin + offset * 13.47;
        auto center = origin + offset * 11.5;
        b.tube(center - up * 1.36, center + up * .164, 6.73, stone, 20, true);
        for (int j = -6; j < 6; j++) {
            auto rim = [&](int k) { return center + ring(pi * k / 12, 6.54) * side; };
            auto a = rim(j), c = rim(j + 1);
            rod(b, a + up * 1.23, c + up * 1.23, .116, rail);
            rod(b, a + up * .41, c + up * .41, .082, rail);
            rod(b, a + up * .16, a + up * 1.23, .094, rail);
        }
        // Kabuto crest. The column legs narrow into the anchorage and
        // flare again above the highest pair of cables.
        struct Section {
            double height, center, width, depth;
        };
        constexpr Section profile[]{{-1.1, 13.52, 3.13, 4.66}, {4.8, 12.37, 2.84, 4.12},
                                    {43., 4.48, 2.29, 3.41},   {48., 2.92, 2.49, 3.41},
                                    {51., 1.51, 3.02, 3.41},   {58., 1.53, 3.06, 3.36},
                                    {61., 1.78, 3.12, 3.3},    {64., 2.44, 2.77, 3.14},
                                    {67., 3.57, 2.67, 2.88},   {69., 4.62, 2.81, 2.58}};
        auto tower = [&](Section t) { return origin + up * t.height + offset * t.center; };
        for (size_t i = 1; i < std::size(profile); i++) {
            auto a = profile[i - 1], c = profile[i];
            b.taper(tower(a), tower(c), a.width, a.depth, c.width, c.depth, porcelain);
            auto seam = [&](Section t) { return tower(t) + offset * (t.width * .5); };
            b.taper(seam(a), seam(c), .071, .38, .071, .38, enamel);
        }
        b.taper(foot - up * .2, foot + up * 1.27, 4.16, 5.39, 3.44, 4.89, enamel);
        // Wheel guards and the bases of the stays occupy the margins of
        // the broad pedestrian paths, leaving the inner paths continuous.
        for (int j = 0; j < 48; j++) {
            double z = -r.half + r.half * j / 24., end = z + r.half / 24.;
            strip(b, r, side * 6.72, z, end, -.4, 5.22, 1.55, rail);
            strip(b, r, side * 6.72, z, end, -1.93, 5.47, .17, enamel);
            strip(b, r, side * 5.97, z, end, .93, .16, .2, rail);
            b.box(r.at(side * 5.97, z, .55), .11, .84, .13, rail);
            if (end < station - 5.1 || z > station + 5.1) {
                for (double h : {.4, .73, 1.23})
                    strip(b, r, side * 12.3, z, end, h, .108, .091, rail);
                for (double dz : {0., 2.17})
                    b.box(r.at(side * 12.3, z + dz, .67), .099, 1.13, .092, rail);
            }
            if (j % 2 == 0) {
                auto a = r.at(side * 5.48, z, -.66), c = r.at(side * 12.38, z, -.58);
                b.beam(a, c, .29, .26, iron);
            }
        }
        for (double end : {-1., 1.}) {
            for (int i = 0; i < 8; i++) {
                double z = station + end * (end > 0 ? 25. + i * 14.83 : 15. + i * 7.54);
                auto top = origin + Vec3{side * (2.21 - .11 * i), 47.4 + i * 1.94, end * 1.41};
                auto toe = r.at(side * 11.52, z, .11);
                auto dir = unit(top - toe);
                b.tube(toe, top, .11, cable, 6);
                b.tube(toe, toe + dir * 2.35, .212, whiteSteel, 8, true);
                b.tube(top - dir * 1.48, top, .26, rail, 7);
                b.taper(toe - up * .51, toe + dir * .78, .88, 1.27, .56, .74, enamel);
            }
        }
        for (int j = -3; j <= 3; j++) {
            double z = 29. * j;
            auto footLight = r.at(side * 6.27, z, .13), head = footLight + up * 6.31;
            b.tube(footLight, head, .077, rail, 6);
            auto tip = head - offset * 1.56;
            rod(b, head, tip, .095, rail);
            b.box(tip - up * .045, .94, .15, .37, rail);
            b.box(tip - up * .125, .9, .064, .32, opal);
        }
        double lo = side < 0 ? -r.half : 94., hi = side < 0 ? -94. : r.half;
        auto a = r.at(0, lo, -.37), c = r.at(0, hi, -.37);
        auto u = r.at(r.edge, lo, -.37) - a, v = r.at(r.edge, hi, -.37) - c;
        web(b, a, c, u, v, a.y + 2., c.y + 2., stone);
        auto edge = side < 0 ? c : a, width = side < 0 ? v : u * (-1.);
        auto bottom = up * (edge.y + 2.);
        b.quad(edge - width - bottom, edge + width - bottom, edge + width, edge - width, stone);
        landing(b, r, side, 31., side < 0 ? 3.19 : 2.42, granite);
    }
    // A faceted bronze silhouette above the upstream nose of the pier.
    auto pedestal = base + across * 20.;
    b.tube(pedestal - up * 1.74, pedestal + up * 2.04, 2.52, damp, 12, true);
    b.taper(pedestal + up * 1.8, pedestal + up * 9.69, 3.12, 3.14, 1.56, 1.63, stone);
    block(b, pedestal, 2.38, 2.67, 9.62, 10.14, granite);
    auto toe = pedestal + up * 10.1, body = toe + Vec3{-.21, 2.68, .52};
    b.taper(toe, body, .48, .45, .68, .92, patina);
    casting(b, body + up * .46, .54, .63, .48, patina);
    for (double s : {-1., 1.}) {
        auto e = body + Vec3{.64, s * .74, s * .85};
        rod(b, body, e, .21, patina);
        rod(b, e, e + Vec3{.82, .66, s * .29}, .15, patina);
    }
}

void eitai(Builder& b) {
    constexpr Road r{92.35, 12.8, 8.3, 7.82, 1.58, 5};
    constexpr Paint powder{0x91a9c2, steel}, blue{0x596d8a, steel}, azure{0x8bbfff, lamp};
    deck(b, r, 40, powder);
    for (int i = -20; i < 20; i++)
        strip(b, r, 0, i * r.half / 20., (i + 1) * r.half / 20., .016, 3.16, 0, {0x925f54, asphalt});
    constexpr double span = 100.584, half = span * .5, step = span / 32.;
    // The surveyed 5.5 m soffit is much lower here than at Chuo.
    // Reference the shoes and heel of every rib to the same spring line.
    double spring = r.at(0, half, .47).y;
    auto top = [&](double x, double z) {
        double t = z / half;
        return Vec3{x, spring + (span / 7.) * (1. - t * t), z};
    };
    for (double s : {-1., 1.}) {
        fence(b, r, s, 64, enamel, 8);
        pierStone(b, half * s, 12.37, 2.93, spring - 5.35);
        block(b, along * (half * s), 25.24, 4.79, spring - 5.34, spring - 4.2, stone);
        for (double x : {-9., 9.}) {
            auto p = Vec3{x, 0, half * s};
            block(b, p, 2.51, 3.29, spring - 4.22, spring - 2.77, cast);
            block(b, p, 2.85, 3.42, spring - 4.18, spring - 3.84, blue);
        }
        for (int i = -20; i < 20; i++) {
            double z = i * r.half / 20., next = z + r.half / 20.;
            strip(b, r, s * 9., z, next, -.32, 1.17, 1.82, blue);
            strip(b, r, s * 9., z, next, -2.07, 1.42, .23, powder);
            strip(b, r, s * 11.94, z, next, -.39, .54, .65, powder);
            auto a = r.at(9. * s, z, -1.56), c = r.at(12.51 * s, z, -.52);
            b.beam(a, c, .24, .32, blue);
            b.box(r.at(4.51 * s, z, -1.1), 9.07, 1.32, .23, blue);
        }
        // One-seventh rise parabolic ribs pass between the pavement and
        // the roadway. A continuous fascia returns over the short spans.
        double x = 9. * s;
        for (int i = -16; i < 16; i++) {
            auto a = top(x, i * step), c = top(x, (i + 1) * step);
            rib(b, a, c, 1.1, 1.91, 1.91, powder);
            rib(b, a + up * .079, c + up * .079, 1.28, .14, .14, blue);
            rib(b, a - up * 1.79, c - up * 1.79, 1.29, .19, .19, blue);
            auto light = across * (.58 * s) - up * .18;
            rod(b, a + light, c + light, .066, azure);
            b.box(a - up * .87, 1.19, 2.01, .108, blue);
            if (std::abs(i) <= 14) {
                auto toe = r.at(x, a.z, -.43), head = a - up * 1.86;
                b.beam(toe, head, .36, .37, blue);
                for (double edge : {-1., 1.})
                    b.beam(toe + along * (.165 * edge), head + along * (.165 * edge), .58, .086, powder);
                b.box(toe + up * .4, .82, 1.52, .83, powder);
            }
        }
        for (double end : {-1., 1.}) {
            auto seat = Vec3{x, spring - 2.93, end * half};
            b.taper(seat, seat + up * 3., 1.54, 2.37, 1.13, 3.09, powder);
            for (int j = 0; j < 8; j++) {
                auto lower = [&](int i) {
                    double t = i / 8.;
                    return Vec3{x, spring - 2.82 + 1.33 * t * (2. - t), end * (half + 14.5 * t)};
                };
                auto a = lower(j), c = lower(j + 1);
                if (end < 0)
                    std::swap(a, c);
                rib(b, a + up * 1.52, c + up * 1.52, 1.1, 1.62, 1.62, powder);
            }
        }
        block(b, along * (89.98 * s), 25.79, 5.02, -3., 5.93, stone);
        landing(b, r, s, 37., s < 0 ? 3.08 : 3.17, granite);
    }
    // Transverse portals and double K bracing above the carriageway.
    for (int i = -9; i <= 9; i++) {
        auto a = top(-9, i * step) - up * .86, c = top(9, i * step) - up * .86;
        b.beam(a, c, .37, .61, blue);
        if (i % 3 == 0)
            b.box((a + c) * .5 - up * .32, 1.46, .12, .71, opal);
        if (std::abs(i) == 9) {
            b.beam(a - up * 1.63, c - up * 1.63, .34, .41, powder);
            for (int j = 0; j < 10; j++)
                rod(b, a + across * (j * 1.8) - up * (j % 2 * 1.63),
                    a + across * ((j + 1) * 1.8) - up * ((j + 1) % 2 * 1.63), .23, powder);
        }
        if (i == 9)
            continue;
        auto m = top(0, (i + .5) * step) - up * .86;
        for (double s : {-1., 1.}) {
            for (int k : {i, i + 1})
                rod(b, top(9. * s, k * step) - up * .86, m, .216, powder);
        }
    }
}

// Bir-Hakeim. The elevated Métro runs on twin files of iron columns
// above the promenade. A stone arcade replaces them on Île aux Cygnes.
constexpr Paint parisIron{0x506760, steel}, shade{0x364948, steel};
void viaduct(Builder& b, const Road& r) {
    constexpr int bays = 60;
    constexpr double first = -159., last = first + bays * 6.;
    constexpr double mid = (first + last) * .5;
    constexpr double y = 16.8;
    block(b, along * mid, 7.3, last - first, y - 1.07, y, parisIron);
    for (double s : {-1., 1.}) {
        for (double offset : {-.72, .72}) {
            double x = s * 1.81 + offset;
            b.box({x, y + .19, mid}, .146, .19, last - first, zinc);
            b.box({x, y + .31, mid}, .206, .067, last - first, iron);
        }
        b.box({s * 3.58, y + .88, mid}, .11, .123, last - first, parisIron);
        for (int j = 0; j < bays; j++) {
            double z = first + j * 6., x = 3.31 * s;
            auto crown = Vec3{x, y - 1.05, z + 3.};
            if (z + 3. < 1. || z + 3. > 17.) {
                auto foot = r.at(x, std::clamp(z + 3., -r.half, r.half), .15);
                if (std::abs(z + 3.) > r.half)
                    foot = {x, 2., z + 3.};
                b.taper(foot, foot + up * .85, .76, .73, .48, .5, shade);
                b.taper(foot + up * .85, crown, .39, .42, .34, .39, parisIron);
                b.taper(crown - up * .79, crown + up * .06, .36, .48, .68, 1.69, shade);
                for (double t : {-1., 1.}) {
                    rod(b, crown - up * .97, crown + along * (t * 1.56), .134, parisIron);
                }
                b.box(crown - up * .94, .53, .174, .58, shade);
            }
            if (s > 0) {
                b.box({0, y - 1.12, z + 3.}, 7.06, .28, .34, shade);
                if (z + 3. < 1. || z + 3. > 17.) {
                    auto light = Vec3{0, y - 1.91, z + 3.};
                    rod(b, light, light + up * .82, .081, shade);
                    b.box(light, .52, .22, .53, opal);
                    b.box(light + up * .125, .7, .12, .7, shade);
                }
                for (int k = 0; k < 5; k++)
                    b.box({0, y + .052, z + .3 + k * 1.2}, 6.78, .12, .26, bronze);
            }
            for (int k = 0; k < 4; k++) {
                auto p = Vec3{s * 3.58, y, z + k * 1.5};
                rod(b, p, p + up * .91 + along * 1.5, .079, parisIron);
                rod(b, p + up * .91, p + along * 1.5, .079, parisIron);
            }
        }
    }
    for (double s : {-1., 1.}) {
        Vec3 p{s * 3.28, 0, 9.};
        block(b, p, 2.43, 17.58, 15.4, 15.93, coping);
        for (double end : {-1., 1.}) {
            auto base = p + along * (8.41 * end);
            auto corner = p + along * (6.43 * end);
            block(b, corner, 2., 4.14, 9., 15.7, limestone);
            block(b, corner, 2.46, 4.33, 14.11, 14.52, stone);
            auto relief = corner + across * (s * 1.03);
            casting(b, relief + up * 12.67, .57, 3.64, 1.77, stone);
            casting(b, relief + up * 14.21, .69, .82, .89, coping);
            rod(b, relief + up * 10.43 + along * 1.16, relief + up * 13.04, .56, coping);
            rod(b, relief + up * 12.18, relief + up * 13.83 - along * 1.62, .4, coping);
            block(b, base, 1.83, 1.09, 9., 10.6, stone);
            b.tube(base + up * 10.6, base + up * 14.18, .52, coping, 9);
        }
    }
    underpass(b, along * 9., 4.39, 8.57, 11.97, 3.17, 15.93);
    auto arc = [&](int i) {
        double t = pi * i / 14;
        return Vec3{-2.31 * std::cos(t), 12.36 + 2.39 * std::sin(t), 9.};
    };
    for (int i = 0; i < 14; i++) {
        auto a = arc(i), c = arc(i + 1), u = along * 8.5;
        b.quad(a - u, c - u, c - along * 4.36, a - along * 4.36, stone);
        b.quad(a + along * 4.36, c + along * 4.36, c + u, a + u, stone);
        for (double s : {-1., 1.}) {
            auto p = (s > 0 ? a : c) + u * s, q = (s > 0 ? c : a) + u * s;
            b.quad(p, q, q + up * (16. - q.y), p + up * (16. - p.y), limestone);
        }
    }
}
void birHakeim(Builder& b) {
    constexpr Road r{118.5, 12.35, 10.35, 9.29, .38};
    deck(b, r, 36, parisIron);
    for (int i = -18; i < 18; i++) {
        double z = i * r.half / 18., end = z + r.half / 18.;
        strip(b, r, 0, z, end, .15, 8.7, .18, walk);
        for (double s : {-1., 1.}) {
            strip(b, r, s * 4.26, z, end, .198, .22, .21, stone);
            strip(b, r, s * 7.43, z, z + 3., .038, .11, 0, stripe);
            strip(b, r, s * 11.89, z, end, -.37, .68, .27, shade);
        }
    }
    constexpr double supports[]{-111., -81., -27., 3., 15., 39., 81., 105.};
    for (int n = 0; n < 7; n++) {
        if (n == 3)
            continue;
        double start = supports[n], reach = supports[n + 1] - start;
        auto curve = [&](double x, int i, int steps) {
            double t = 2. * i / steps - 1.;
            return r.at(x, start + reach * i / steps, -.73 - 3.64 * t * t);
        };
        for (int k = 0; k < 10; k++) {
            double x = (k - 4.5) * 2.62;
            bool outer = k == 0 || k == 9;
            int count = outer ? 18 : 10;
            for (int i = 0; i < count; i++) {
                auto a = curve(x, i, count), c = curve(x, i + 1, count);
                rib(b, a, c, outer ? .61 : .34, .81, .81, outer ? parisIron : shade);
                if (outer) {
                    rib(b, a - up * .73, c - up * .73, .73, .21, .21, cast);
                    auto upper = r.at(x, a.z, -.5);
                    b.beam(a, upper, .24, .19, parisIron);
                    if (std::abs(i - 9) > 3)
                        rod(b, a + up * .31, (a + c) * .5 + up * ((upper.y - a.y) * .57), .119, shade);
                }
            }
        }
    }
    for (double z : {-81., -27., 39., 81.}) {
        pierStone(b, z, 12.39, 2.36, 4.09);
        block(b, along * z, 24., 3.16, 4., 8.68, shade);
        for (double s : {-1., 1.}) {
            Vec3 p{s * 12., 4.2, z};
            auto hub = p + up * 2.;
            casting(b, hub, .82, 2.02, 1.48, patina);
            casting(b, hub + up * 1.48, .62, .82, .6, parisIron);
            for (double t : {-1., 1.}) {
                rod(b, p + along * (t * .94), hub, .42, patina);
                rod(b, hub + up * .79, p + up * 4.21 + along * (t * 1.17), .36, patina);
            }
        }
    }
    auto island = along * 9.;
    block(b, island, 31.4, 18., -3., 9.21, stone);
    block(b, island, 31.94, 18.8, .29, 1.17, granite);
    block(b, island, 31.63, 18.41, 8.37, 8.79, coping);
    // Belvédère Susan-Travers fills the rounded upstream end of the
    // island. Its inner wall rises behind the lower quayside walk.
    auto belvedere = Vec3{20.51, 0, 4.09};
    b.tube(belvedere + up * 2.16, belvedere + up * 8.86, 7.34, stone, 24, true);
    b.tube(belvedere + up * 8.85, belvedere + up * 9.2, 7.58, coping, 24, true);
    block(b, belvedere - across * 3.37, 8.44, 13.95, 2.3, 9.23, stone);
    for (int i = -7; i < 7; i++) {
        auto point = [&](int q) { return belvedere + ring(q * pi / 12., 7.36); };
        auto a = point(i), c = point(i + 1);
        b.beam(a + up * 9.62, c + up * 9.62, .44, .89, limestone);
        b.beam(a + up * 10.12, c + up * 10.12, .55, .15, coping);
        for (double h : {4.47, 6.68, 8.35})
            rod(b, a + up * h, c + up * h, .071, joint);
    }
    block(b, belvedere, 4.6, 3.18, 9.15, 9.56, granite);
    block(b, belvedere, 4.19, 2.85, 9.56, 10.98, limestone);
    block(b, belvedere, 4.38, 2.98, 10.98, 11.23, coping);
    horse(b, belvedere + up * 11.23, unit({.99, 0, -.21}), Group::Rider);
    for (double s : {-1., 1.}) {
        fence(b, r, s, 76, parisIron, 6);
        block(b, along * (s * 113.3), 24.76, 11., -3., 8.62, stone);
        landing(b, r, s, 35., 4.03, stone);
    }
    viaduct(b, r);
}

constexpr Sight bridges[]{
    {"Pont d'Iena", "Paris", {48.859807, 2.292074, 16.29}, 19.5, 109., -45.9, 0., iena, true},
    {"Pont Alexandre III", "Paris", {48.863662, 2.313548, 30.94}, 30., 118., 4.38, 12., alexandre, true},
    {"Pont de l'Alma", "Paris", {48.863466, 2.301754, 19.02}, 25., 106., -3.6, 0., alma, true},
    {"Westminster Bridge", "London", {51.500847, -0.121778, 17.72}, 15., 144., 92.5, 0., westminster, true},
    {"Chuo Ohashi", "Tokyo", {35.671730, 139.784369, 78.92}, 36., 143., -19.2, 12., chuo, true},
    {"Eitai Bridge", "Tokyo", {35.676304, 139.787558, 22.33}, 14., 131., 104.8, 0., eitai, true},
    {"Pont de Bir-Hakeim", "Paris", {48.855692, 2.287580, 17.75}, 29., 209., -33., 30., birHakeim, true},
};
} // namespace

std::span<const Sight> riverCrossings() {
    return bridges;
}
} // namespace frog
