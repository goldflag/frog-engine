#include "alamo.hpp"
#include "mesh_builder.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace frog::alamo {
namespace {
using namespace architecture;

// The near side of 720 Steiner is the plan datum. In the local frame
// x climbs Steiner towards Hayes, z projects over the front steps.
// Fits in tools/alamo.md use this same right-handed frame.
constexpr Vec3 anchor{12.2, 0, 1848.9}, along{.159, 0, .987}, front{-.987, 0, .159};
constexpr Vec3 right{1, 0, 0}, outward{0, 0, 1};
constexpr Paint slate{0x57514c, shingles}, charcoal{0x494945, shingles}, iron{0x423e38, steel},
    concrete{0xa49b90, weathered}, copper{0x6c7366, steel}, zincTrim{0xb1a79b, steel},
    brick{0x795747, weathered}, putty{0xd9d1be}, recess{0x483e33}, brass{0xc39e52, steel};
struct Livery {
    Paint siding, trim, panel, relief, sashBar, door, base;
};
struct House {
    double centre, offset, datum;
    Livery paint;
};
// The six houses from north to south. Keep the cornices parallel to the
// horizon. Only the individual stair flights descend to the street grade.
constexpr House row[] = {
    {0.,
     .0,
     62.55,
     {{0xb7a56f, clapboard}, {0xe6d9ae}, {0x8a7741}, {0xcebe80}, {0x464032}, {0x47301e}, {0xa49568}}},
    {7.05,
     .0,
     63.12,
     {{0x87917e, clapboard}, {0xe9e7d7}, {0x646d5a}, {0xc7bf98}, {0x464641}, {0x41362a}, {0x8c9181}}},
    {14.1,
     .02,
     63.82,
     {{0xe4c68e, clapboard}, {0xf4efdc}, {0x862d24}, {0xd9ac59}, {0xd2cdc3}, {0xe6e4d9}, {0x88473d}}},
    {21.14,
     .29,
     64.48,
     {{0xd4baa7, clapboard}, {0xebe1cc}, {0x754336}, {0xbd856f}, {0xf1e8d9}, {0x68362e}, {0xa59781}}},
    {28.17,
     .11,
     65.17,
     {{0x95bfcc, clapboard}, {0xf5edd7}, {0x365b70}, {0xc0a56e}, {0xe9e8df}, {0x32546a}, {0x7cabab}}},
    {35.28,
     -.02,
     65.83,
     {{0xd5c297, clapboard}, {0xf0e8d4}, {0x926b39}, {0xcdb065}, {0xebe9dd}, {0x362d2a}, {0x967e5b}}}};
constexpr double landing = 2.34, eave = 9.54, peak = 12.82;
constexpr double flank = 3.16, porch = -1.962, leftPost = -3.035, rightPost = -.886;
constexpr Paint darkPane{0x283038, sash}, ivoryPane{0xeee9de, sash}, sagePane{0xb7c3bd, sash},
    oatmealPane{0xc1af8c, sash}, coolPane{0x637d83, sash};

// Keep the envelope, reveals, projections and window units visible in
// flight. The separate set of smaller mouldings drops as one unit.
struct Millwork {
    Builder& house;
    Builder trim;
    Millwork(Builder& b, double x, double y, double z) : house(b) {
        Vec3 p = anchor + along * x + front * z + up * y;
        house.orient(p, front);
        house.start();
        trim.name = house.name;
        trim.orient(p, front);
        trim.start();
    }
    void finish() {
        auto& m = trim.meshes.back();
        m.maxPixelMetres = .18f;
        if (!m.indices.empty())
            house.meshes.push_back(std::move(m));
    }
};

// Vertical face in the frame of any of the three canted sections of a
// projecting bay. Dimensions are full widths and heights throughout.
struct Wall {
    Millwork& shop;
    Vec3 centre{}, axis{right};
    Vec3 p(double x, double y, double d) const { return centre + axis * x + up * y + cross(axis, up) * d; }
    void face(double x, double y, double d, double w, double h, Paint paint) const {
        shop.house.panel(p(x, y, d), axis * (w * .5), up * (h * .5), paint);
    }
    void line(double x, double y, double d, double w, double h, Paint paint) const {
        shop.trim.panel(p(x, y, d), axis * (w * .5), up * (h * .5), paint);
    }
    void band(double x, double y, double d, double w, double h, double thickness, Paint paint,
              bool fine = false) const {
        (fine ? shop.trim : shop.house).beam(p(x - w * .5, y, d), p(x + w * .5, y, d), thickness, h, paint);
    }
    void frame(double x, double y, double d, double w, double h, double width, Paint paint) const {
        for (int sign : {-1, 1}) {
            line(x + sign * (w - width) * .5, y, d, width, h, paint);
            line(x, y + sign * (h - width) * .5, d, w - 2 * width, width, paint);
        }
    }
    void sashWindow(double x, double y, double w, double h, Paint glass, Paint edge, Paint sashColor,
                    bool transom = false) const {
        face(x, y, .012, w + .173, h + .21, recess);
        face(x, y, .026, w, h, glass);
        for (int s : {-1, 1}) {
            band(x + s * (w * .5 + .048), y, .068, .10, h + .10, .13, edge);
            band(x, y + s * (h * .5 + .049), .067, w + .28, .113, .151, edge);
        }
        double split = y + h * (transom ? .23 : .04);
        frame(x, y, .048, w, h, std::min(.051, .081 * w), sashColor);
        band(x, split, .066, w, .07, .062, sashColor, true);
        line(x, split - .05, .062, w, .027, recess);
        band(x, y - h * .5 - .096, .13, w + .323, .076, .19, edge, true);
        band(x, y + h * .5 + .119, .111, w + .29, .069, .169, edge, true);
        if (transom) {
            line(x, y + h * .356, .051, w - .079, h * .20, {0x584e3f});
            int count = std::max(2, int(w / .18));
            double pitch = (w - .094) / count;
            for (int i = 0; i < count; ++i) {
                double a = x + (i + .5 - .5 * count) * pitch;
                double b = y + h * .356;
                // Coloured diamond lights on a dark transom.
                for (int s : {-1, 1}) {
                    shop.trim.beam(p(a, b - .092 * s, .072), p(a + pitch * .5, b, .072), .009, .014,
                                   zincTrim);
                    shop.trim.beam(p(a, b - .092 * s, .072), p(a - pitch * .5, b, .072), .009, .014,
                                   zincTrim);
                }
                line(a, b, .065, pitch * .50, .071, (i % 3 == 0) ? coolPane : oatmealPane);
            }
        }
    }
};

void board(Builder& b, Vec3 a, Vec3 end, double depth, double width, Paint paint) {
    // An inclined rake board lies in a vertical plane, unlike a ridge
    // beam. Its true width is perpendicular to the pitch.
    Vec3 v = unit(cross(outward, end - a)) * (.5 * width);
    Vec3 u = outward * (.5 * depth);
    b.quad(a - v + u, end - v + u, end + v + u, a + v + u, paint);
    b.quad(a + v + u, end + v + u, end + v - u, a + v - u, paint);
    b.quad(a - v - u, end - v - u, end - v + u, a - v + u, paint);
    b.panel(a, v, u * -1., paint);
    b.panel(end, v, u, paint);
}
void post(Builder& b, double x, double z, double low, double high, Paint trim, Paint accent) {
    double knee = low + .76;
    b.box({x, (low + knee) * .5, z}, .193, knee - low, .192, trim);
    b.taper({x, knee, z}, {x, high, z}, .149, .15, .109, .11, trim);
    for (double level : {low + .088, knee, high - .066}) {
        b.box({x, level, z}, .251, .116, .252, trim);
        b.box({x, level + .013, z}, .257, .036, .259, accent);
    }
}
void balustrade(Builder& b, double x, double y, double z, double span, double height, Paint body, Paint trim,
                int style) {
    double pitch = style == 0 ? .235 : .168;
    int count = std::max(3, int(span / pitch));
    b.box({x, y + .025, z}, span, .09, .117, body);
    b.box({x, y + height, z}, span + .078, .086, .167, body);
    b.box({x, y + height + .057, z}, span + .118, .036, .189, trim);
    double length = height - .055;
    for (int i = 0; i < count; ++i) {
        double cx = x + span * ((i + .5) / count - .5);
        if (style == 0) {
            for (int s : {-1, 1})
                b.beam({cx - .086, y + .46 * height + s * .16, z}, {cx + .086, y + .46 * height - s * .16, z},
                       .034, .045, body);
        } else if (style == 1) {
            b.box({cx, y + .52 * height, z}, .064, length, .071, body);
            b.box({cx, y + .52 * height, z}, .115, .086, .115, trim);
        } else {
            b.tube({cx, y + .053, z}, {cx, y + height - .027, z}, .038, body, 6);
            b.box({cx, y + .24 * height, z}, .09, .086, .092, trim);
        }
    }
}
void spandrel(Builder& b, double mid, double y, double z, double span, double rise, Paint face, Paint band,
              bool scallop) {
    // The opening is a shallow arch cut out of a timber panel. The
    // depth of its soffit catches light independently of the street wall.
    int count = scallop ? 18 : 12;
    auto arc = [&](int i) {
        double a = pi * i / count;
        double dy = std::sin(a);
        if (scallop)
            dy = std::min(1., dy * 2.3);
        return Vec3{mid - .5 * span * std::cos(a), y - rise * (1. - dy) - .06, z};
    };
    Vec3 back{0, 0, -.119};
    for (int i = 0; i < count; ++i) {
        auto a = arc(i), d = arc(i + 1);
        b.quad(a, d, {d.x, y, z}, {a.x, y, z}, face);
        b.quad(d, a, a + back, d + back, face);
        b.quad(a + back, {a.x, y, z - .119}, {d.x, y, z - .119}, d + back, face);
        board(b, a + outward * .014, d + outward * .014, .065, .045, band);
    }
}
void finial(Builder& b, Vec3 p, Paint trim, Paint band) {
    b.tube(p, p + up * .43, .036, trim, 6);
    b.tube(p + up * .294, p + up * .392, .063, band, 8, true);
    b.tube(p + up * .43, p + up * .59, .051, trim, 8, true);
}

// Full-depth shingled roofs, chimney breasts, and the individual patterns
// of the attic fronts. A pierced lattice distinguishes the southern house.
void attic(Millwork& shop, const Livery& l, int id) {
    auto& b = shop.house;
    auto& t = shop.trim;
    constexpr double edge = 3.292, fore = 1.34, run = 16.;
    double height = peak + (id == 4 ? .18 : 0.);
    Paint roof = id == 2 ? slate : charcoal;
    for (int side : {-1, 1}) {
        Vec3 toe{side * edge, eave, fore}, top{0, height, fore}, end{0, 0, -(run + fore)};
        if (side > 0)
            b.quad(toe, toe + end, top + end, top, roof);
        else
            b.quad(top, top + end, toe + end, toe, roof);
        b.box({side * (edge - .073), eave - .056, .5 * (fore - run)}, .163, .184, run + fore, l.trim);
        b.tube({side * edge, eave + .04, fore}, {side * edge, eave + .04, -run}, .075, copper, 6);
        // Multi-course verge with a shadow gap and applied button mouldings.
        board(b, toe, top, .15, .165, l.trim);
        board(t, toe + Vec3{0, -.155, .037}, top + Vec3{0, -.155, .037}, .127, .069, l.panel);
        board(t, toe + Vec3{0, -.237, .08}, top + Vec3{0, -.237, .08}, .088, .051, l.trim);
        for (int k = 2; k < 20; k++) {
            double s = k * .05;
            Vec3 p = toe * (1. - s) + top * s;
            if (id == 4)
                t.tube(p + outward * .083, p + outward * .143, .052, l.relief, 8, true);
            else if (id != 2 && id != 3)
                t.box(p + Vec3{0, -.15, .114}, .043, .076, .064, l.trim);
        }
        b.box(toe + Vec3{0, .04, 0}, .122, .47, .133, l.trim);
        t.box(toe + Vec3{0, .255, 0}, .168, .076, .172, l.relief);
        if (id == 2 || id == 4)
            finial(t, toe + up * .202, l.trim, l.panel);
    }
    b.triangle({-edge, eave, fore - .107}, {edge, eave, fore - .107}, {0, height, fore - .107}, l.siding);
    b.triangle({edge, eave, -run + .095}, {-edge, eave, -run + .095}, {0, height, -run + .095}, l.siding);
    b.box({0, eave - .173, fore - .59}, 6.38, .334, 1.58, l.siding);
    b.box({0, eave - .102, fore}, 6.69, .145, .26, l.trim);
    b.box({0, eave - .215, fore - .056}, 6.626, .085, .21, l.panel);
    b.box({0, eave - .409, fore - .079}, 6.556, .095, .237, l.trim);
    for (int k = -10; k <= 10; k++) {
        t.box({k * .301, eave - .235, fore + .04}, .109, .122, .127, l.trim);
        if (id == 1 || id == 3 || id == 4)
            t.tube({k * .301, eave - .32, fore + .011}, {k * .301, eave - .32, fore + .081}, .071, l.relief,
                   8, true);
    }
    finial(t, {0, height, fore}, l.trim, l.panel);
    // Slightly inset fascia triangles. 716 has oxblood panels, 710
    // carries a square trellis with an arched fan above the window.
    Wall g{shop, {0, 0, fore - .104}};
    if (id == 5) {
        g.face(0, eave + 1.08, .008, 1.32, 1.72, l.panel);
        for (int j = 0; j < 10; j++)
            for (int k = -13; k <= 13; k++) {
                double x = .191 * k, y = .154 + .188 * j;
                if (std::abs(x) < .735 || std::abs(x) + y > 2.93)
                    continue;
                g.line(x, eave + y, .026, .129, .133, l.panel);
            }
        for (int j = 0; j < 12; ++j) {
            double angle = pi * j / 12;
            Vec3 p{0, eave + 1.785, fore - .071};
            t.triangle(p, p + Vec3{.63 * std::cos(angle), .59 * std::sin(angle), 0},
                       p + Vec3{.63 * std::cos(angle + pi / 12), .59 * std::sin(angle + pi / 12), 0},
                       l.relief);
        }
    } else {
        for (int side : {-1, 1}) {
            double x1 = side * .844, x2 = side * 2.45;
            Vec3 a{x1, eave + .272, fore - .084}, c{x2, eave + .272, fore - .084},
                d{x1, eave + 1.81, fore - .084};
            Paint field = id == 2 ? l.panel : l.siding;
            if (side > 0)
                t.triangle(a, c, d, field);
            else
                t.triangle(a, d, c, field);
            Paint edgePaint = id == 3 ? l.panel : l.trim;
            for (auto p : {std::pair{a, c}, std::pair{c, d}, std::pair{d, a}})
                board(t, p.first + outward * .019, p.second + outward * .019, .064, .073, edgePaint);
        }
        g.line(0, eave + .274, .022, 1.16, .296, l.panel);
        g.frame(0, eave + .274, .033, 1.168, .305, .056, l.trim);
        g.line(0, eave + .274, .039, .066, .221, l.trim);
        t.box({0, eave + 2.345, fore + .08}, .069, 1.02, .095, l.trim);
    }
    Paint pane = id < 2 ? darkPane : id == 2 ? ivoryPane : coolPane;
    if (id >= 4) {
        for (int s : {-1, 1})
            g.sashWindow(s * .298, eave + 1.056, .445, 1.139, pane, l.trim, l.sashBar);
    } else
        g.sashWindow(0, eave + 1.082, 1.056, 1.034, pane, l.trim, l.sashBar, id == 3);
    Wall rear{shop, {0, 0, -run}, right * -1};
    rear.sashWindow(0, eave + 1.018, .881, 1.137, coolPane, l.trim, l.sashBar);
    b.tube({0, height, fore}, {0, height, -run}, .075, roof, 6);
    Vec3 chimney{id == 4 ? -1.52 : 1.31, height - .47, -5.08 - 1.12 * (id % 4)};
    b.box(chimney, .558, 2.22, .916, brick);
    b.box(chimney + up * 1.087, .651, .18, 1.02, iron);
    t.box(chimney + up * .886, .585, .091, .951, brick);
    b.tube(chimney + up * 1.126, chimney + up * 1.58, .125, copper, 8, true);
    b.tube(chimney + up * 1.55, chimney + up * 1.638, .172, iron, 8, true);
    t.tube({-2.49, eave + .535, -2.63}, {-2.49, eave + 2.522, -2.63}, .082, zincTrim, 7, true);
}

void bay(Millwork& shop, const Livery& l, int id) {
    // One set of full-height corner boards ties both storeys together.
    constexpr Vec3 frontLine[] = {{-.647, 0, .013}, {.01, 0, 1.082}, {2.30, 0, 1.082}, {flank, 0, .013}};
    auto& b = shop.house;
    auto& t = shop.trim;
    for (int j = 0; j < 3; ++j) {
        Vec3 a = frontLine[j], c = frontLine[j + 1];
        double span = length(c - a);
        Wall w{shop, (a + c) * .5, unit(c - a)};
        w.face(0, 5.888, 0., span, 6.45, l.siding);
        for (auto y : {2.727, 6.127, 9.024}) {
            w.band(0, y, .052, span + .117, .208, .153, l.trim);
            w.band(0, y - .117, .067, span + .147, .064, .179, l.panel, true);
            w.band(0, y + .127, .084, span + .15, .075, .194, l.trim, true);
        }
        for (int k = 0; k < 2; ++k) {
            double y = k ? 7.953 : 4.507;
            Paint glass = id == 0                         ? oatmealPane
                          : id == 3                       ? darkPane
                          : id == 1 || id == 2 || id == 5 ? ivoryPane
                                                          : sagePane;
            double width = span - (j == 1 ? .545 : .435);
            w.sashWindow(0, y, width, k ? 1.867 : 2.052, glass, l.trim, l.sashBar, j == 1 && id >= 2);
            // Applied panels under the windows run continuously over
            // the angles of the bay, with a different count on each lot.
            int count = j == 1 ? (id == 2 ? 6 : id == 1 ? 1 : 4) : 1;
            double dx = (span - .24) / count;
            for (int i = 0; i < count; ++i) {
                double x = (i + .5 - .5 * count) * dx;
                double sill = k ? 6.572 : 3.132;
                w.line(x, sill, .015, dx - .037, .324, id == 1 ? l.trim : l.panel);
                w.frame(x, sill, .034, dx - .049, .314, .052, l.trim);
                if (id != 2)
                    w.line(x, sill, .038, dx - .183, .157, l.siding);
            }
        }
        Vec3 base = a + up * 2.668;
        b.quad(base, Vec3{a.x, 2.668, -.05}, Vec3{c.x, 2.668, -.05}, c + up * 2.668, l.trim);
        for (auto p : {a, c}) {
            b.box(p + up * 5.932, .13, 6.514, .13, l.trim);
            t.box(p + up * 8.764, .173, .118, .196, l.relief);
            t.box(p + up * 6.562, .163, .436, .167, l.trim);
        }
        if (j == 1 && id == 5)
            b.beam(w.p(-span * .56, 5.964, .11), w.p(span * .56, 5.964, .11), .295, .272, l.siding);
    }
}

void garage(Millwork& shop, const Livery& l, int id) {
    Wall w{shop};
    if (id == 1) {
        w.face(1.265, 1.061, .036, 2.88, 2.804, l.panel);
        w.sashWindow(1.265, 1.362, 2.493, 1.796, darkPane, l.trim, l.sashBar);
        for (int k = 0; k < 3; k++)
            w.band(.592 + k * .673, 1.362, .071, .059, 1.793, .083, l.trim, true);
        return;
    }
    constexpr double x = 1.265;
    double width = (id == 2 ? 2.63 : 2.807);
    auto shade = id == 4 ? l.siding : id == 2 ? putty : id == 3 ? l.trim : l.base;
    w.face(x, 1.236, .034, width + .14, 2.775, recess);
    w.face(x, 1.258, .052, width, 2.669, shade);
    w.band(x, 2.453, .096, width + .23, .158, .202, l.trim);
    for (int side : {-1, 1})
        w.band(x + side * (width * .5 + .074), 1.133, .108, .114, 2.73, .241, l.trim);
    int count = id == 2 ? 3 : 4;
    for (int k = 0; k < 4; ++k) {
        double y = .513 + k * .511;
        w.line(x, y - .255, .065, width, .016, recess);
        for (int j = 0; j < count; ++j) {
            double a = x + width * ((j + .5) / count - .5);
            w.frame(a, y, .067, width / count - .084, .344, .023,
                    id == 2   ? l.relief
                    : id == 4 ? l.base
                              : l.trim);
            if (k == 2 && (id == 0 || id == 2 || id == 3))
                w.line(a, y, .082, width / count - .16, .222, darkPane);
        }
    }
    w.band(x + .82, 1.08, .107, .215, .077, .071, iron, true);
    // The narrow tradesman's passage alongside the middle door.
    if (id == 2 || id == 4) {
        w.face(-.493, 1.083, .03, .495, 2.619, recess);
        for (int k = 0; k < 6; ++k)
            w.band(-.707 + .083 * k, 1.086, .06, .021, 2.547, .029, l.trim, true);
    }
}

// Each stair is a solid flight. The first riser is set below the
// downhill corner of the public sidewalk. The lighter coping follows
// the pitch while each tread stays level.
void stairs(Millwork& shop, const Livery& l, int id) {
    auto& b = shop.house;
    auto& t = shop.trim;
    double centre = porch - (id == 2 ? .064 : 0.);
    double span = id == 2 ? 1.56 : 1.827;
    double start = 1.283, reach = (id == 5 ? 3.546 : 4.019);
    double foot = -.107, run = (reach - start) / 13., rise = (landing - foot) / 13.;
    b.box({porch, (landing - .778) * .5, .61}, 2.391, landing + .778, 1.352, l.base);
    b.box({porch, landing - .069, .629}, 2.415, .134, 1.333, concrete);
    for (int i = 0; i < 13; i++) {
        double level = landing - (i + 1) * rise, z = start + (i + .5) * run;
        b.box({centre, (level - .608) * .5, z}, span, level + .608, run, {0x9c9082, apron});
        b.box({centre, level - .037, z + .018}, span + .05, .084, run + .036, {0xb8ac9d, apron});
        t.box({centre, level - .103, z + run * .5 + .012}, span, .021, .025, concrete);
    }
    for (int s : {-1, 1}) {
        double x = centre + s * (span * .5 + .069);
        Vec3 root{x, foot, reach - .045}, head{x, landing, start - .026};
        Paint body = id == 2 ? l.base : id == 1 || id == 3 ? l.siding : l.base;
        auto a = root + up * .635, c = head + up * .635;
        b.taper({x, -.58, (reach + start) * .5}, {x, foot + .533, (reach + start) * .5}, .18,
                reach - start + .061, .18, reach - start + .061, body);
        for (int sign : {-1, 1}) {
            double px = x + .09 * sign;
            Vec3 toe{px, a.y, a.z}, top{px, c.y, c.z}, base{px, foot + .531, c.z}, low{px, foot + .531, a.z};
            if (sign == 1)
                b.quad(toe, low, base, top, body);
            else
                b.quad(toe, top, base, low, body);
        }
        b.beam(a, c, .204, .117, body);
        b.beam(a + up * .063, c + up * .063, .23, .048, id == 2 ? l.panel : l.trim);
        t.tube(a + up * .218, c + up * .218, .032, iron, 7, true);
        for (int k = 0; k < 4; ++k) {
            auto p = a + (c - a) * (k / 3.);
            t.tube(p, p + up * .22, .027, iron, 6);
        }
        b.box({x, foot + .243, reach - .06}, .216, .958, .244, body);
        b.box({x, foot + .713, reach - .06}, .253, .061, .274, id == 2 ? l.panel : l.trim);
        t.tube({x, foot + .736, reach - .06}, {x, foot + .87, reach - .06}, .043, iron, 7, true);
        b.box({x, landing - .56, start - .073}, .208, 2.72, .303, body);
        b.box({x, landing + .756, start - .073}, .241, .107, .351, l.trim);
    }
    if (id == 2) {
        b.box({-.614, .253, 2.037}, .512, .726, 1.73, l.base);
        t.box({-.614, .638, 2.037}, .521, .112, 1.782, l.panel);
    }
}

void door(Millwork& shop, const Livery& l, double x, double y, double z, bool pair) {
    Wall w{shop, {x, y, z}};
    double span = pair ? 1.54 : 1.196;
    w.face(0, 1.287, .062, span + .17, 2.576, recess);
    int wings = pair ? 2 : 1;
    for (int k = 0; k < wings; ++k) {
        double width = span / wings, dx = (k + .5 - .5 * wings) * width;
        w.band(dx, 1.127, .091, width - .024, 2.21, .059, l.door);
        w.line(dx, 1.531, .126, width - .261, .91, darkPane);
        w.frame(dx, 1.531, .149, width - .218, 1.02, .043, l.trim);
        for (int i = 0; i < 2; ++i)
            w.frame(dx, .321 + .414 * i, .144, width - .217, .321, .048, l.panel);
        w.band(dx + (k == 0 ? .5 * width - .127 : .127 - .5 * width), .981, .171, .048, .207, .047, brass,
               true);
        w.band(dx, .79, .156, .286, .056, .031, brass, true);
    }
    for (int side : {-1, 1})
        w.band(side * (span * .5 + .049), 1.297, .12, .101, 2.604, .231, l.trim);
    w.band(0, 2.247, .136, span + .138, .071, .151, l.trim);
    w.band(0, 2.634, .113, span + .273, .161, .298, l.trim);
    w.face(0, 2.404, .11, span - .036, .251, coolPane);
    for (int k = -2; k < 3; k++)
        w.line(k * span * .164, 2.404, .137, .033, .251, l.trim);
}

void porchWork(Millwork& shop, const Livery& l, int id) {
    auto& b = shop.house;
    auto& t = shop.trim;
    Wall main{shop};
    stairs(shop, l, id);
    door(shop, l, porch, landing, .014, id == 4);
    // Enamel address over the transom. A shallow casting frames the
    // letters and a pair of fixing screws catches the light.
    main.band(porch, landing + 2.631, .283, .413, .178, .059, brass, true);
    main.line(porch, landing + 2.631, .316, .385, .148, {uint32_t(720 - 2 * id), porcelain});
    for (double x : {leftPost, rightPost}) {
        post(b, x, 1.098, landing, 5.752, l.trim, l.panel);
        post(b, x, 1.098, 6.074, 8.936, l.trim, l.relief);
    }
    for (double y : {5.971, 8.996}) {
        b.box({porch, y, .599}, 2.598, .287, 1.322, l.trim);
        b.box({porch, y + .031, 1.235}, 2.658, .077, .213, l.panel);
        t.box({porch, y + .11, 1.239}, 2.68, .064, .21, l.trim);
    }
    bool arched = id == 0 || id == 2 || id == 4;
    if (arched) {
        spandrel(b, porch, 5.859, 1.205, 2.172, 1.06, l.trim, l.panel, false);
        spandrel(t, porch, 5.779, 1.233, 2.103, .961, l.trim, l.trim, false);
        for (int sign : {-1, 1})
            b.box({porch + sign * .963, 4.686, 1.172}, .315, .148, .235, l.trim);
    } else {
        for (int j = -5; j <= 5; j++)
            t.box({porch + j * .17, 5.619, 1.168}, .057, .393, .076, l.trim);
        t.box({porch, 5.427, 1.176}, 2.16, .069, .086, l.trim);
        if (id == 5) {
            for (int sign : {-1, 1})
                board(b, {porch, 6.609, 1.33}, {porch + sign * 1.322, 6.036, 1.33}, .215, .102, l.trim);
            b.triangle({porch - 1.283, 6.035, 1.283}, {porch + 1.283, 6.035, 1.283}, {porch, 6.577, 1.283},
                       l.panel);
        }
    }
    for (int sign : {-1, 1}) {
        double x = porch + sign * .997;
        double y = arched ? 5.479 : 5.322;
        Vec3 a{x, y, 1.242};
        auto b0 = a + right * (-sign * .313), c = a - up * .356;
        if (sign > 0)
            t.triangle(a, b0, c, l.relief);
        else
            t.triangle(a, c, b0, l.relief);
    }
    main.sashWindow(porch, 7.836, 1.119, 1.861,
                    id == 0   ? oatmealPane
                    : id == 1 ? darkPane
                              : ivoryPane,
                    l.trim, l.sashBar);
    if (id != 2 && id != 5) {
        balustrade(t, porch, 6.18, 1.119, 1.963, .493, l.trim, l.panel, id % 3);
        for (int sign : {-1, 1}) {
            b.box({porch + sign * 1.037, 6.45, 1.116}, .178, .66, .164, l.trim);
            t.tube({porch + sign * 1.037, 6.704, 1.117}, {porch + sign * 1.037, 6.8, 1.117}, .087, l.relief,
                   7, true);
        }
    }
    if (id != 5) {
        spandrel(t, porch, 8.931, 1.187, 2.142, .396, l.trim, l.relief, true);
        for (int j = -4; j <= 4; j++)
            t.box({porch + j * .117, 8.715, 1.182}, .046, .271, .052, l.trim);
        t.box({porch, 8.574, 1.185}, 1.136, .081, .083, l.trim);
    } else {
        for (int j = -9; j <= 9; j++)
            t.box({porch + j * .102, 8.747, 1.19}, .042, .561, .074, l.trim);
        t.box({porch, 8.474, 1.186}, 2.048, .071, .101, l.trim);
    }
    b.box({porch, 5.769, .394}, .052, .238, .051, iron);
    b.box({porch, 5.653, .394}, .32, .141, .328, brass);
    b.box({porch, 5.486, .394}, .173, .243, .172, {0xffd399, litOffice});
}

void house(Builder& b, int id) {
    auto& h = row[id];
    auto& l = h.paint;
    Millwork s{b, h.centre, h.datum, h.offset};
    // Preserve the measured lot setback at the rear and the daylight
    // gap on both sides of each house.
    b.box({0, (eave - 3.64) * .5, -7.93}, 2 * flank, eave + 3.64, 15.86, l.siding);
    b.box({0, .06, -7.913}, 2 * flank + .035, 5.01, 15.881, l.base);
    for (int sign : {-1, 1}) {
        b.box({sign * (flank - .046), 4.692, .012}, .134, 9.243, .137, l.trim);
        Wall side{s, {sign * flank, 0, -7.762}, outward * (-sign)};
        for (double x : {-4.26, -.273, 3.443}) {
            for (double y : {4.21, 7.86})
                side.sashWindow(x, y, .936, 1.652, sagePane, l.trim, l.sashBar);
        }
        Wall rear{s, {0, 0, -15.861}, right * -1.};
        for (double y : {.961, 4.234, 7.825})
            rear.sashWindow(1.436 * sign, y, 1.493, 1.795, coolPane, l.trim, l.sashBar);
        b.tube({sign * flank, 1.351, -15.925}, {sign * flank, 9.53, -15.925}, .072, copper, 6);
    }
    attic(s, l, id);
    bay(s, l, id);
    garage(s, l, id);
    porchWork(s, l, id);
    s.finish();
}

// 722 Steiner turns the corner onto Grove with a hip roof and two angled
// banks of windows. A small projecting porch sits over its entrance.
void corner(Builder& b) {
    Millwork s{b, -8.82, 61.856, -1.03};
    auto& t = s.trim;
    constexpr Paint wall{0x515f6f, clapboard}, edge{0xf1efe3}, accent{0x6c342d};
    constexpr double width = 4.389, depth = 16.312, cap = 9.39, ridge = 14.01;
    b.box({0, (cap - 4.7) * .5, -depth * .5}, width * 2, cap + 4.7, depth, wall);
    Vec3 a{-width - .125, cap, 1.15}, c{width + .125, cap, 1.15}, d{c.x, cap, -depth - .22}, e{a.x, cap, d.z};
    Vec3 u{0, ridge, -3.37}, v{0, ridge, -12.04};
    b.triangle(a, c, u, slate);
    b.quad(c, d, v, u, slate);
    b.triangle(d, e, v, slate);
    b.quad(e, a, u, v, slate);
    for (auto y : {9.348, 9.087, 5.771, 2.457}) {
        b.box({0, y, -7.606}, 9.106, .128, 17.642, edge);
        t.box({0, y + .095, -7.606}, 9.14, .043, 17.724, wall);
    }
    for (int k = -17; k <= 17; k++) {
        Vec3 p{k * .249, 9.220, 1.203};
        t.tube(p, p + outward * .065, .116, edge, 8, true);
        t.tube(p + outward * .057, p + outward * .078, .076, accent, 8, true);
    }
    b.box({0, 9.189, .385}, 8.74, .532, 1.467, wall);
    finial(t, u, edge, accent);
    for (int sign : {-1, 1}) {
        Wall side{s, {sign * width, 0, -8.08}, outward * (-sign)};
        for (double x : {-5.533, -2.802, 1.211, 4.752})
            for (double y : {1.23, 4.13, 7.617})
                side.sashWindow(x, y, 1.012, 1.907, coolPane, edge, edge);
        Wall rear{s, {0, 0, -depth}, right * -1.};
        for (double y : {1.207, 4.363, 7.482})
            rear.sashWindow(sign * 2.191, y, 1.491, 1.826, sagePane, edge, edge);
        double offset = sign * 2.423;
        Vec3 line[] = {{offset - 1.838, 0, .004},
                       {offset - 1.013, 0, 1.034},
                       {offset + 1.013, 0, 1.034},
                       {offset + 1.838, 0, .004}};
        for (int i = 0; i < 3; ++i) {
            auto r = line[i + 1] - line[i];
            Wall w{s, (line[i] + line[i + 1]) * .5, unit(r)};
            double span = length(r);
            w.face(0, 5.837, 0., span, 6.531, wall);
            w.face(0, .376, .0, span, 4.329, wall);
            for (int k = 0; k < 2; ++k) {
                double y = k ? 7.679 : 4.151;
                if (sign < 0 && i == 2 && !k) {
                    w.face(0, 3.754, .025, 1.144, 2.464, accent);
                    w.frame(0, 3.754, .06, 1.166, 2.498, .089, edge);
                    w.face(0, 4.042, .045, .796, 1.179, darkPane);
                    w.frame(0, 4.042, .067, .91, 1.253, .052, edge);
                    w.band(.368, 3.446, .102, .054, .138, .062, brass, true);
                } else {
                    w.sashWindow(0, y, span - .38, 2.069, sign == 1 ? darkPane : ivoryPane, edge, edge);
                    w.frame(0, y - 1.356, .055, span - .134, .333, .059, edge);
                }
            }
            w.band(0, 5.564, .079, span + .159, .196, .167, accent);
            w.band(0, 5.441, .098, span + .151, .057, .178, edge, true);
            w.band(0, 2.628, .067, span + .145, .216, .183, edge);
            w.sashWindow(0, 1.342, span - .477, 1.201, darkPane, edge, iron);
        }
        for (int side : {-1, 1})
            board(b, {offset, 6.035, 1.269}, {offset + side * .94, 5.701, 1.269}, .114, .104, edge);
        b.triangle({offset - .945, 5.711, 1.209}, {offset + .945, 5.711, 1.209}, {offset, 6.055, 1.209},
                   accent);
        if (sign < 0) {
            balustrade(t, offset, 5.863, 1.105, 2.02, .469, edge, edge, 2);
            b.box({offset, 5.857, 1.121}, 2.133, .094, .321, edge);
        }
    }
    Wall w{s};
    w.sashWindow(0, 4.27, .638, .939, darkPane, edge, edge);
    w.band(.026, 3.444, .082, .423, .173, .087, edge, true);
    w.line(.026, 3.444, .129, .385, .148, {722, porcelain});
    for (int side : {-1, 1}) {
        double x = side * 2.786, z = -3.821 + side * 2.208;
        b.box({x, 10.758, z}, .61, 3.053, .834, brick);
        b.box({x, 12.268, z}, .731, .149, .96, accent);
        t.box({x, 12.371, z}, .753, .077, .987, edge);
        t.tube({x, 12.39, z}, {x, 12.68, z}, .196, iron, 8, true);
    }
    // The corner entry is in the return of the projecting bay. A short
    // flight reaches a half-landing before turning towards the pavement.
    b.box({-.498, .843, 1.016}, 1.535, 3.417, 1.82, wall);
    b.box({-.496, 2.491, 1.027}, 1.566, .148, 1.947, concrete);
    b.box({1.968, .292, 1.226}, 1.193, 2.381, 1.498, wall);
    for (int k = 0; k < 6; ++k) {
        double x = .384 + .199 * k, level = 2.386 - .179 * k;
        b.box({x, (level - .88) * .5, 1.226}, .20, level + .88, 1.438, concrete);
    }
    for (int k = 0; k < 9; ++k) {
        double z = 2.091 + .241 * k, level = 1.312 - .169 * k;
        b.box({1.968, (level - .88) * .5, z}, 1.193, level + .88, .244, concrete);
    }
    auto fence = [&](Vec3 start, Vec3 end, int bars) {
        t.tube(start + up * .821, end + up * .821, .028, iron, 6, true);
        t.tube(start + up * .164, end + up * .164, .019, iron, 6);
        for (int k = 0; k <= bars; ++k) {
            auto p = start + (end - start) * (double(k) / bars);
            t.tube(p - up * .167, p + up * .872, k == 0 || k == bars ? .029 : .014, iron, 5);
        }
    };
    fence({-1.207, 2.56, 1.918}, {.262, 2.56, 1.918}, 9);
    fence({.262, 2.56, 1.918}, {1.415, 1.479, 1.918}, 8);
    for (double x : {1.415, 2.502})
        fence({x, 1.479, 1.918}, {x, .089, 4.112}, 14);
    fence({2.502, 1.479, .875}, {2.502, 1.479, 1.918}, 6);
    // The Grove doorway and its masonry cheek walls.
    Wall porchWall{s, {-width, 0, -1.421}, outward};
    porchWall.face(0, 3.806, .036, 1.406, 2.42, accent);
    porchWall.face(0, 4.025, .053, .927, 1.234, darkPane);
    porchWall.frame(0, 3.806, .057, 1.525, 2.511, .107, edge);
    b.box({-width - .382, 5.399, -1.485}, 1.483, .136, 2.258, edge);
    b.box({-width - .431, .661, -1.51}, .944, 3.879, 1.88, concrete);
    for (int k = 0; k < 16; ++k) {
        double y = 2.405 - .204 * k;
        b.box({-width - 1.017 - .241 * k, (y - 1.324) * .5, -1.505}, .242, y + 1.324, 1.631, concrete);
    }
    for (int sign : {-1, 1}) {
        double z = -1.505 + sign * .765;
        b.box({-width - .846, 3.976, z}, .119, 2.837, .119, edge);
        fence({-width - .899, 2.602, z}, {-width - 4.678, -.609, z}, 19);
    }
    s.finish();
}

// The pale apartment house immediately uphill provides the termination
// of the street silhouette. The inner lightwell opens towards the east.
void apartments(Builder& b) {
    Millwork s{b, 57.11, 67.682, 2.54};
    auto& t = s.trim;
    constexpr Paint face{0xe6d8be, apron}, trim{0xf2ebdc}, shade{0xa99576}, matteGlass{0x394652, sash};
    b.box({0, 10.25, -5.09}, 30.35, 26.94, 10.18, face);
    for (int sign : {-1, 1})
        b.box({sign * 10.577, 10.25, -12.341}, 9.18, 26.94, 4.368, face);
    for (auto y : {3.076, 20.751, 23.605}) {
        b.box({0, y, -.029}, 30.853, .275, .624, trim);
        for (int sign : {-1, 1})
            b.box({sign * 15.144, y, -7.152}, .504, .269, 14.911, trim);
    }
    b.box({0, 23.926, -.101}, 31.19, .24, 1.31, trim);
    b.box({0, 23.737, -5.1}, 30.118, .064, 10.15, {0x948b7e, asphalt});
    for (int sign : {-1, 1})
        b.box({sign * 10.577, 23.737, -12.341}, 9.103, .064, 4.341, {0x948b7e, asphalt});
    // Grouped sashes and thin spandrels follow alternating three-window
    // and two-window bays. Ground-level glazing is behind the trees.
    auto fenestration = [&](Wall w, double x, int count) {
        for (int floor = 0; floor < 7; ++floor) {
            double y = 4.628 + 2.914 * floor;
            w.face(x, y, .017, count * .816 + .274, 2.789, shade);
            w.face(x, y, .028, count * .816 + .157, 2.255, trim);
            for (int k = 0; k < count; ++k) {
                double u = x + .818 * (k + .5 - .5 * count);
                w.face(u, y, .041, .696, 1.932,
                       (k + floor + int(std::abs(x))) % 5 == 1 ? ivoryPane : matteGlass);
                w.line(u, y + .142, .062, .696, .058, trim);
                w.frame(u, y, .055, .77, 2.022, .034, trim);
            }
            w.band(x, y - 1.094, .104, count * .816 + .165, .087, .22, trim, true);
        }
    };
    Wall w{s};
    for (int sign : {-1, 1}) {
        for (double x : {3.504, 8.407, 12.785})
            fenestration(w, sign * x, 3);
        fenestration(w, sign * 5.957, 2);
        Wall side{s, {sign * 15.175, 0, -7.4}, outward * (-sign)};
        for (double x : {-5.3, -2.314, 1.95, 5.1})
            fenestration(side, x, 2);
        side.band(0, 23.918, .15, 15.062, .213, .841, trim);
        for (double x : {2.51, 8.525, 12.347})
            w.face(sign * x, 1.445, .023, 1.581, 1.482, matteGlass);
    }
    fenestration(w, 0, 2);
    // The split entrance reaches the landing under the lower balcony.
    w.face(0, 1.302, .08, 2.767, 2.872, recess);
    for (int sign : {-1, 1}) {
        w.face(sign * .543, 1.256, .107, 1.062, 2.821, iron);
        w.face(sign * .543, 1.549, .141, .947, 1.849, matteGlass);
        w.band(sign * .109, 1.131, .186, .078, .321, .067, brass, true);
        w.band(sign * 1.279, 1.37, .151, .291, 3.034, .272, trim);
    }
    w.band(0, 2.754, .199, 2.713, .121, .466, trim);
    w.band(0, 2.943, .129, .437, .193, .177, brass, true);
    w.line(0, 2.943, .219, .385, .148, {700, porcelain});
    for (int i = -27; i <= 27; i++)
        t.box({.547 * i, 23.492, .228}, .184, .231, .631, trim);
    // Switchback fire escape. Each adjacent run shares one platform.
    for (int i = 0; i < 7; ++i) {
        double y = 3.581 + 2.914 * i;
        b.box({0, y, .65}, 2.767, .098, 1.366, iron);
        for (double level : {.497, .939})
            t.box({0, y + level, 1.291}, 2.723, .047, .043, iron);
        for (int k = -8; k <= 8; k++)
            t.box({k * .165, y + .462, 1.288}, .026, .984, .028, iron);
        if (!i)
            continue;
        for (double z : {.124, .833}) {
            double x = (i % 2 ? 1.276 : -1.276);
            t.beam({-x, y - 2.914, z}, {x, y, z}, .089, .119, iron);
            t.beam({-x, y - 2.112, z}, {x, y + .802, z}, .041, .052, iron);
        }
        for (int k = 1; k < 14; ++k) {
            double a = k / 14.;
            t.box({(i % 2 ? 1.276 : -1.276) * (2. * a - 1.), y - 2.914 * (1. - a), .482}, .241, .034, .746,
                  iron);
        }
    }
    s.finish();
}
// Individual rosettes in the small planted borders. Keep the leaf bases
// buried in the planter. The coloured tips share the same wind shelter.
void borderPlant(Builder& b, Vec3 root, double h, int flower) {
    constexpr Paint colour[] = {{0x64703c}, {0x54652e}, {0x7d8449}, {0x475430}, {0x838249}};
    constexpr Paint bloom[] = {{0xa54f3d}, {0xe6d09e}, {0xdf8748}, {0xbd674b}};
    for (int i = 0; i < 34; ++i) {
        auto d = ring(i * 2.4 + root.x), side = cross(up, d);
        double reach = .216 + i * .017;
        auto knee = root + (d * (.373 * reach) + up * (.423 + .14 * std::cos(i * 3.2))) * h;
        auto tip = root + (d * reach + up * (.932 - .017 * i + .183 * std::sin(i * 4.1))) * h;
        auto wing = side * (h * (.112 - .048 * std::cos(i * 2.22)));
        auto paint = colour[(i + flower) % 5];
        b.triangle(root, knee + wing, knee - wing, paint);
        b.triangle(knee - wing, knee + wing, tip, paint);
        if (i < 5 && flower > 0) {
            Vec3 a = side * (h * .069), c = d * (h * .069), top = tip + up * (h * .083);
            auto hue = bloom[flower % 4];
            b.triangle(tip + a, tip + c, top, hue);
            b.triangle(tip + c, tip - a, top, hue);
            b.triangle(tip - a, tip - c, top, hue);
            b.triangle(tip - c, tip + a, top, hue);
        }
    }
}

// Grade each cut and tree well against the same source grid as the
// street. The highest point is at the stoop. A dip in the apron runs
// out to the public walk, clear of the through pedestrian route.
void frontage(Builder& b) {
    if (b.bayGround.empty())
        return;
    b.orient(anchor, front);
    b.start();
    b.meshes.back().maxPixelMetres = .143f;
    auto grade = [&](double u, double v, double lift) {
        auto p = b.origin + b.rotate({u, 0, v});
        return Vec3{u, elevation(b.bayGround, p.x, p.z, bayExtent) * .1 + lift, v};
    };
    constexpr Paint joint{0x746f66, apron}, soil{0x594634, apron}, limestone{0xaba294, apron};
    constexpr Paint paving[] = {{0x948f83, apron}, {0x979088, apron}, {0xa09c94, apron}, {0x8e8981, apron}};
    auto edges = [&](Vec3 a, Vec3 c, Paint paint) { b.quad(a, c, c - up * .24, a - up * .24, paint); };
    for (int i = 0; i < 6; ++i) {
        double centre = row[i].centre;
        double start = i ? .5 * (centre + row[i - 1].centre) : centre - 3.528;
        double end = i < 5 ? .5 * (centre + row[i + 1].centre) : centre + 3.537;
        double pitch = (end - start) / 6.;
        for (int a = 0; a < 6; ++a) {
            double x = start + a * pitch;
            for (int k = 0; k < 5; ++k) {
                double z = -.105 + k * 1.128;
                auto lip = [&](double u, double v) {
                    double step = std::clamp((1.899 - std::abs(u - centre - 1.265)) / .752, .0, 1.);
                    double lift = .117 - .061 * step;
                    return grade(u, v, lift * (1. - .873 * std::clamp((v - 3.863) / 1.616, .0, 1.)));
                };
                Vec3 lo = lip(x, z), lf = lip(x, z + 1.128), rf = lip(x + pitch, z + 1.128),
                     ro = lip(x + pitch, z);
                b.quad(lo, lf, rf, ro, paving[(i + int(k == 2) + int(a <= 1)) % 4]);
                if (i == 0 && a == 0)
                    edges(lf, lo, joint);
                if (k == 4)
                    edges(rf, lf, joint);
                if (i == 5 && a == 5)
                    edges(ro, rf, joint);
                if (k == 0)
                    edges(lo, ro, joint);
                if (k == 1 || k == 4)
                    b.quad(lo + up * .006, lo + up * .006 + outward * .014, ro + up * .006 + outward * .014,
                           ro + up * .006, joint);
                if (a == 0 || a == 3 || a == 5)
                    b.quad(lo + up * .005, lf + up * .005, lf + up * .005 + right * .018,
                           lo + up * .005 + right * .018, joint);
            }
        }
    }
    // These are inventory trunk positions on the 37.5 cm grid. A few
    // cutouts are offset to leave the adjacent stair cheeks clear.
    constexpr double wells[][2] = {{-.16, 4.73},  {9.77, 4.43},  {17.57, 4.48}, {24.19, 4.48}, {32.11, 4.57},
                                   {40.15, 4.39}, {45.45, 4.49}, {62.53, 4.58}, {66.29, 4.81}};
    int index = 0;
    for (auto& well : wells) {
        double u = well[0], v = well[1], half = index == 2 ? .456 : .755, depth = index == 4 ? .576 : .716;
        double lift = index < 5 ? .128 : .044;
        Vec3 corners[4] = {grade(u - half, v - depth, lift), grade(u - half, v + depth, lift),
                           grade(u + half, v + depth, lift), grade(u + half, v - depth, lift)};
        // Centre the contact gradient at the trunk rather than the
        // centre of a well that had to move around the steps.
        auto& vertices = b.meshes.back().vertices;
        size_t first = vertices.size();
        b.quad(corners[0], corners[1], corners[2], corners[3], soil);
        for (int k = 0; k < 4; ++k) {
            auto& vertex = vertices[first + k];
            vertex.u = float(corners[k].x - (index == 2 ? 17.78 : index == 4 ? 32.20 : u));
            vertex.v = float(corners[k].z - (index == 2 ? 4.21 : index == 4 ? 4.25 : v));
            auto a = corners[k], c = corners[(k + 1) % 4];
            edges(c, a, joint);
            b.beam(a, c, .131, .084, k == 1 ? joint : limestone);
        }
        for (int k = 0; k < 3; ++k)
            borderPlant(b, grade(u - .63 * half + .03 * k, v - depth * .73 + .177 * k, lift - .05),
                        .134 + .046 * k, 0);
        ++index;
    }
    // The corner house has a low retaining wall around a raised garden.
    for (int side : {-1, 1}) {
        double start = side == -1 ? -14.83 : -6.09, end = side == -1 ? -7.56 : -3.554;
        double middle = (start + end) * .5;
        auto p = grade(middle, 4.629, .487);
        b.box({middle, p.y - .651, 4.562}, end - start, 1.29, .274, {0x575b60});
        b.box({middle, p.y, 4.562}, end - start + .053, .106, .36, limestone);
        b.box({middle, p.y - .637, 3.69}, end - start - .211, 1.253, 1.53, {0x5a4837, asphalt});
        for (int k = 0; k < int((end - start) / .389); ++k) {
            auto x = start + .31 + k * .389;
            borderPlant(b, {x, p.y - .058, 4.032 + .211 * std::sin(x * 3.)}, .526 + .166 * std::sin(x * 2.8),
                        k % 4);
            borderPlant(b, {x + .039, p.y - .056, 3.426 + .223 * std::cos(x * 4.2)},
                        .827 + .217 * std::cos(x * 2.2), k % 3);
        }
        auto e = side == -1 ? end : start;
        b.box({e, p.y - .645, 3.243}, .163, 1.26, 2.713, {0x565c64});
        auto a = grade(e, 4.582, -.12);
        b.tube(a, a + up * 1.461, .035, iron, 7, true);
    }
    // Pair of inset iron gates, meeting at the centre of the short walk.
    for (int side : {-1, 1}) {
        double x = side == -1 ? -7.56 : -6.09;
        double y = grade(x, 4.582, .188).y;
        for (double rise : {.0, .763})
            b.tube({x, y + rise, 4.582}, {x - side * .728, y + rise, 4.582}, .017, iron, 6);
        for (int i = 1; i <= 6; i++) {
            double col = x - side * .118 * i;
            b.tube({col, y - .03, 4.582}, {col, y + .834, 4.582}, .012, iron, 5);
        }
    }
    for (auto u : {10.315, 13.372, 23.914, 31.668, 39.214}) {
        auto p = grade(u, 1.026, .124);
        b.taper(p - up * .241, p + up * .298, .416, .436, .566, .581, {0x956552});
        b.box(p + up * .297, .602, .073, .626, {0x86503f});
        borderPlant(b, p + up * .288, .681, 1 + int(u) % 3);
    }
}
} // namespace

void paintedLadies(architecture::Builder& b) {
    for (int i = 0; i < 6; ++i)
        house(b, i);
    corner(b);
    apartments(b);
    frontage(b);
}

// The convenience station on the hill is a low stucco building. The
// single FB03 rectangle has the right orientation but its height is
// 22.1 m. See the city preservation photographs in tools/alamo.md.
void parkHouse(architecture::Builder& b) {
    b.orient({-121.695, 78.70, 1886.461}, {.513, 0, -.858});
    b.start();
    constexpr Paint stucco{0xe0dacb, apron}, cap{0xb9b4a8, apron}, screen{0x404e42, steel},
        green{0x355e4a, steel}, tar{0x77746a, asphalt}, black{0x252923};
    b.box({0, .994, .735}, 7.984, 4.376, 4.199, stucco);
    b.box({0, .812, -1.911}, 5.53, 4.062, 1.861, stucco);
    b.box({0, 3.194, .735}, 7.842, .067, 4.131, tar);
    b.box({0, 2.87, -2.092}, 5.457, .064, 1.434, tar);
    for (int sign : {-1, 1}) {
        b.box({0, 3.287, .735 + sign * 2.051}, 8.066, .416, .124, stucco);
        b.box({0, 3.516, .735 + sign * 2.051}, 8.124, .078, .183, cap);
        b.box({.0, 2.817, .735 + sign * 2.103}, 7.997, .081, .152, cap);
        b.box({sign * 3.954, 3.282, .735}, .128, .431, 4.162, stucco);
        b.box({sign * 3.954, 3.516, .735}, .194, .077, 4.179, cap);
        b.box({sign * 3.997, 2.817, .735}, .141, .081, 4.191, cap);
        b.box({sign * 2.697, 2.98, -2.104}, .142, .276, 1.514, cap);
        // Recessed entrance with the lamp and jamb held in the same
        // local frame as the service wing. Terrain slopes to the north.
        double x = sign * 3.999;
        double y = sign > 0 ? -.098 : .168;
        b.box({x, y + 1.124, .297}, .082, 2.246, .999, black);
        b.box({x + sign * .039, y + 1.112, .297}, .061, 2.207, .834, green);
        b.box({x + sign * .091, y + 1.023, .504}, .058, .19, .068, brass);
        b.box({x + sign * .07, y + 2.51, .297}, .204, .21, .352, screen);
        b.box({x + sign * .171, y + 2.51, .297}, .039, .142, .244, {0xf7e8be, lamp});
        b.box({x + sign * .321, y - .316, .297}, .686, .64, 1.264, cap);
        b.tube({x + sign * .047, -.815, 2.594}, {x + sign * .047, 3.428, 2.594}, .049, copper, 6);
        b.box({sign * 2.753, .923, -1.945}, .128, 2.733, .957, green);
    }
    b.box({0, 2.98, -2.792}, 5.491, .276, .137, cap);
    for (int k = -1; k <= 1; k++) {
        double x = k * 2.536, w = k ? .728 : 1.381;
        b.box({x, 2.442, 2.857}, w + .078, .631, .113, cap);
        b.box({x, 2.442, 2.926}, w, .528, .037, black);
        for (int j = -2; j <= 2; ++j)
            b.box({x, 2.442 + j * .102, 2.954}, w, .053, .045, screen);
    }
    for (double x : {-3.448, -1.138, 1.138, 3.448})
        b.box({x, 1.004, 2.841}, .171, 3.538, .093, stucco);
    if (b.bayGround.empty())
        return;
    auto garden = [&](double x, double z) {
        auto p = b.origin + b.rotate({x, 0, z});
        return Vec3{x, .1 * elevation(b.bayGround, p.x, p.z, bayExtent) - b.origin.y, z};
    };
    b.start();
    b.meshes.back().maxPixelMetres = .126f;
    for (int k = -5; k <= 5; ++k)
        borderPlant(b, garden(k * .647, 3.456 + .181 * std::cos(k * 2.33)) - up * .063,
                    .56 + .172 * std::cos(k * 3.11), 0);
    for (int sign : {-1, 1}) {
        auto p = Vec3{sign * 4.625, sign > 0 ? -.095 : .17, .297};
        auto finish = garden(sign * 7.217, .297) - up * .018;
        b.beam(p - up * .157, finish - up * .157, 1.248, .314, cap);
        for (double z : {-.374, .958}) {
            auto d = outward * (z - .297);
            b.beam(p + d - up * .087, finish + d - up * .087, .094, .205, stucco);
        }
    }
}

bool replaces(float east, float south, float height) {
    if (std::abs(east + 121.695f) < .21f && std::abs(south - 1886.461f) < .21f &&
        std::abs(height - 22.1f) < .1f)
        return true;
    if (east < 18 || east > 31 || south < 1836 || south > 1907)
        return false;
    // Arithmetic means of the FB03 rings, including the recessed rear
    // service wells. The separate garages and the Grove wing survive.
    constexpr Vec3 sites[] = {{21.91, 13, 1838.90}, {20.52, 12, 1848.33}, {21.07, 12, 1854.59},
                              {21.64, 12, 1861.65}, {22.74, 12, 1867.83}, {24.54, 12, 1875.63},
                              {25.70, 12, 1882.65}, {28.42, 24, 1903.92}};
    for (auto p : sites)
        if (std::abs(east - p.x) < .85 && std::abs(south - p.z) < .85 && std::abs(height - p.y) < .5)
            return true;
    return false;
}

uint32_t streetTree(uint32_t position, uint32_t traits) {
    double x = (position & 65535u) * .375 - 12288. - anchor.x;
    double z = (position >> 16) * .375 - 12288. - anchor.z;
    if (x < -10. || x > 10. || z < -3. || z > 69.)
        return traits;
    double u = x * along.x + z * along.z, v = x * front.x + z * front.z;
    // The street-tree inventory supplies diameter. Re-estimate height
    // only for the clipped canopies along this side of the block.
    bool palm = (traits >> 30u) == 1u || (traits >> 30u) == 2u;
    if (u < -1.5 || u > 68. || v < 3.8 || v > 5.2 || palm || (traits & 256u))
        return traits;
    return (traits & ~255u) | (3u << 30) | std::min(traits & 255u, 23u + ((traits >> 12u) % 4u));
}
} // namespace frog::alamo
