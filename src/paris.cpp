// Original procedural models in metres. The Paris starter's projected
// footprints, the museum plans and photographic references are listed in
// tools/paris.md. Each mass closes below grade so it can stand on relief.
#include "paris.hpp"
#include "clock_hands.hpp"
#include "vector_tile.hpp"
#include <algorithm>

namespace frog {
namespace {
using namespace architecture;
constexpr Vec3 east{1., 0., 0.}, south{0., 0., 1.}, west{-1., 0., 0.}, north{0., 0., -1.};
constexpr Paint parisStone{0xd0bda0, ashlar}, honey{0xbda98e, ashlar}, cut{0xe1d2b6, ashlar}, buff{0xc2af94},
    chalk{0xe1d2b6}, carved{0xa39179}, shadow{0x615748}, soot{0x373433}, slate{0x434953, steel},
    seam{0x737b7f, steel}, pewter{0x888f94, steel}, brass{0xc79747, steel}, bronze{0x425149, steel},
    pane{0x39464d, glass}, warm{0xffb668, litOffice}, casement{0x394047, office}, skylight{0x738689, glass};

// Outside-looking-in conventions. X goes right as seen from the street,
// Z comes toward the viewer. Upright details work on any side of a mass.
struct Front {
    Builder& b;
    Vec3 foot, out;
    Vec3 across = cross(up, out);

    Vec3 at(double x, double y, double z = 0.) const { return foot + across * x + up * y + out * z; }
    Front move(double x, double y, double z = 0.) const { return {b, at(x, y, z), out}; }
    void face(double x, double y, double z, double w, double h, Paint p) const {
        b.panel(at(x, y, z), across * (.5 * w), up * (.5 * h), p);
    }
    void rib(double x, double y, double z, double w, double h, double d, Paint p) const {
        b.beam(at(x - .5 * w, y, z), at(x + .5 * w, y, z), d, h, p);
    }
    // Short projection with a separate shadowed underside. The buried
    // surface is omitted on the many repeated lintels and capitals.
    void ledge(double x, double y, double z, double w, double h, double d, Paint p) const {
        face(x, y, z + d, w, h, p);
        b.panel(at(x, y + .5 * h, z + .5 * d), out * (.5 * d), across * (.5 * w), p);
        b.panel(at(x, y - .5 * h, z + .5 * d), across * (.5 * w), out * (.5 * d), carved);
        for (double side : {-1., 1.})
            b.panel(at(x + side * w * .5, y, z + d * .5), out * (-side * .5 * d), up * (.5 * h), p);
    }
};

// Shallow seated and standing figures taper toward either end of a
// classical pediment. Keep the drapery attached to the stone backing.
void sculptedRelief(Front f, double width, double height, int count) {
    for (int j = -count; j <= count; j++) {
        double u = double(j) / (count + 1.);
        double x = width * .445 * u;
        double s = j < 0 ? -1. : 1.;
        double k = std::abs(u);
        double h = height * (.83 - .818 * k);
        double lean = .068 * std::sin(j * 2.47) - s * .021;
        double y = .09 * height;
        Paint m = j % 3 ? parisStone : cut;
        auto v = [&](double a, double b, double z = .064) {
            return f.at(x + a * h * s, y + b * h, z * h + .033);
        };
        Vec3 hip = v(.03, .42), chest = v(lean, .729), head = v(lean - .031, .912, .077);
        f.b.tube(hip, chest, .137 * h, m, 7, true);
        f.b.tube(chest, head, .068 * h, m, 6);
        f.b.tube(head - up * (.081 * h), head + up * (.084 * h), .074 * h, m, 7, true);
        for (double side : {-1., 1.}) {
            Vec3 shoulder = chest + f.across * (side * .093 * h);
            Vec3 elbow = shoulder + f.across * (side * .092 * h) - up * (h * (.072 + .061 * side));
            Vec3 hand = elbow + f.across * (side * .105 * h) + up * (.131 * h * std::cos(j * 1.11 + side));
            f.b.tube(shoulder, elbow, .061 * h, m, 5);
            f.b.tube(elbow, hand, .043 * h, m, 5);
            Vec3 knee = v(.33 * k + side * .094, .25 + .092 * k, .163);
            Vec3 foot = v(.49 * k + side * .172, .007, .078);
            f.b.tube(hip, knee, .112 * h, m, 6);
            f.b.tube(knee, foot, .084 * h, m, 5);
        }
    }
}

// A pair of cut-stone slopes over a recessed tympanum.
enum class Relief { plain, ornaments, figures };
void pediment(Front f, double w, double h, double depth, Relief relief = Relief::plain) {
    auto a = f.at(-w * .5, 0), c = f.at(w * .5, 0), top = f.at(0, h);
    f.b.triangle(a, c, top, honey);
    if (w > 7.) {
        // A finished rear face and pitched cap remain visible in orbit.
        Vec3 back = f.out * (-std::min(w * .22, depth * 2.48));
        f.b.triangle(c + back, a + back, top + back, honey);
        f.b.quad(a, top, top + back, a + back, pewter);
        f.b.quad(top, c, c + back, top + back, pewter);
        f.b.quad(c, a, a + back, c + back, carved);
    }
    if (relief == Relief::figures) {
        sculptedRelief(f, w, h, 5);
    } else if (relief == Relief::ornaments) {
        for (int j = -5; j <= 5; j++) {
            double x = w * j / 13., y = h * (.82 - std::abs(j) * .129);
            f.b.triangle(f.at(x - w * .045, .05, .04), f.at(x + w * .045, .05, .04), f.at(x, y, .04),
                         (j & 1) ? chalk : buff);
        }
    }
    double scale = std::clamp(w * .042, .085, .48);
    Vec3 offset = f.out * (depth * .38);
    f.b.beam(a + offset, top + offset, depth, scale, cut);
    f.b.beam(top + offset, c + offset, depth, scale, cut);
    f.ledge(0., -.12 * scale, 0., w + scale * 1.6, scale, depth, cut);
}

void column(Builder& b, Vec3 base, double height, double r, Paint shaft = parisStone) {
    b.box(base + up * (r * .46), r * 2.72, r * .92, r * 2.72, cut);
    b.tube(base + up * (r * .9), base + up * (height - r * 1.15), r, shaft, 8);
    b.taper(base + up * (height - r * 1.23), base + up * (height - r * .24), r * 2., r * 2., r * 2.97,
            r * 2.97, parisStone);
    b.box(base + up * (height - .14 * r), r * 3.18, .28 * r, r * 3.18, cut);
}

// True tunnel from one face of the gateway to the other, with a circular
// soffit and two stone spandrels. The adjoining piers close both springings.
void vault(Front f, double width, double spring, double top, double depth, int steps = 10) {
    double r = width * .5;
    auto point = [&](int i) {
        double a = pi * i / steps;
        return f.at(-r * std::cos(a), spring + r * std::sin(a));
    };
    auto edge = [&](Vec3 p) { return p + up * (top - dot(p - f.foot, up)); };
    Vec3 back = f.out * depth;
    for (int i = 0; i < steps; i++) {
        auto a = point(i), c = point(i + 1), d = edge(c), e = edge(a);
        f.b.quad(a, c, d, e, parisStone);
        f.b.quad(c - back, a - back, e - back, d - back, parisStone);
        f.b.quad(a, a - back, c - back, c, honey);
        for (double end : {.035, -depth - .035}) {
            Vec3 j = a + f.out * end, k = c + f.out * end;
            auto origin = f.at(0, spring, end);
            auto wide = [&](Vec3 p) { return p + (p - origin) * .133; };
            if (end > 0.)
                f.b.quad(j, k, wide(k), wide(j), cut);
            else
                f.b.quad(k, j, wide(j), wide(k), cut);
        }
    }
}

void sash(Front f, double width, double height, Paint glass, bool rails = true) {
    double t = std::min(width * .075, .125);
    f.face(0., .49 * height, .028, width + 3.2 * t, height + 3.4 * t, carved);
    f.face(0., .48 * height, .057, width + 1.7 * t, height + 1.45 * t, soot);
    f.face(0., height * .5, .086, width, height, glass);
    if (rails) {
        f.face(0., height * .5, .11, t * .96, height, carved);
        f.face(0., height * .656, .119, width, t * .97, carved);
        if (height > 3.5 && width > 1.85) {
            for (double u : {-.25, .25})
                f.face(u * width, height * .5, .105, t * .37, height, soot);
            for (int j = 1; j < 6; j++)
                if (j != 4)
                    f.face(0., height * j / 6., .108, width, t * .41, soot);
        }
    }
}

void archHead(Front f, double r, Paint body) {
    Vec3 p = f.at(0., 0., .058);
    auto arc = [&](int i) {
        double a = i * pi / 8.;
        return f.at(r * std::cos(a), r * std::sin(a), .058);
    };
    for (int i = 0; i < 8; i++) {
        auto u = arc(i), v = arc(i + 1);
        f.b.triangle(p, u, v, body);
        f.b.quad(u, p + (u - p) * 1.14, p + (v - p) * 1.14, v, cut);
    }
}

// A figure cut down to the drapery, shoulders and head that survive at
// viewing distance. Vary the pose and avoid a single flat roof silhouette.
void finial(Builder& b, Vec3 p, double h, int i, Paint paint = chalk) {
    double turn = (i % 3 - 1) * .058, lean = (i % 2 ? 1. : -1.);
    auto waist = p + up * (.52 * h) + east * (turn * h);
    auto bust = waist + up * (.293 * h) - east * (turn * h * .52);
    b.taper(p, waist, h * .308, h * .27, h * .181, h * .139, paint);
    b.taper(waist, bust, h * .18, h * .136, h * .275, h * .178, paint);
    auto head = bust + up * (h * .156) + east * (h * turn * .45);
    b.taper(bust, head, h * .083, h * .106, h * .137, h * .126, paint);
    if (h > 1.84) {
        b.taper(head, head + up * (.04 * h), h * .139, h * .127, h * .064, h * .061, paint);
        for (double sign : {-1., 1.}) {
            auto shoulder = bust + east * (sign * .117 * h);
            auto elbow = shoulder + east * (sign * .081 * h) - up * ((sign == lean ? .135 : .212) * h);
            auto hand = elbow + east * (sign * -.057 * h) + up * ((sign == lean ? .151 : -.168) * h) +
                        south * (.081 * h);
            b.tube(shoulder, elbow, .065 * h, paint, 4);
            b.tube(elbow, hand, .047 * h, paint, 4);
        }
    }
}

void cornice(Builder& b, Vec3 p, double w, double d) {
    b.box(p - up * .46, w + .32, .45, d + .32, honey);
    b.box(p - up * .18, w + .67, .17, d + .67, carved);
    b.box(p + up * .09, w + 1.03, .31, d + 1.03, cut);
}

// Double pitch in zinc or slate. Dormers and lead rolls are separate so
// smooth roofs, chimneys and glazed lanterns can share this cross-section.
void mansard(Builder& b, Vec3 p, double w, double d, double h, Paint metal) {
    double step = std::min({w * .23, d * .23, h * .58});
    auto knuckle = p + up * (.71 * h);
    b.taper(p, knuckle, w, d, w - 2 * step, d - 2 * step, metal);
    b.taper(knuckle, p + up * h, w - 2 * step + .22, d - 2 * step + .22, w - step * 3.7, d - step * 3.7,
            pewter);
    b.box(knuckle, w - 2 * step + .42, .15, d - 2 * step + .42, seam);
}

void chimney(Builder& b, Vec3 p, double h, double w) {
    b.box(p + up * (.5 * h), w, h, w * .76, honey);
    b.box(p + up * (h - .2 * w), w * 1.26, w * .35, w, cut);
    b.box(p + up * (h + .04 * w), w * 1.07, .13 * w, w * .86, carved);
}

void dormers(Front f, double span, int count, Paint casing = cut) {
    for (int j = 0; j < count; j++) {
        double u = ((j + .5) / count - .5) * span;
        // A triangular cheek either side of a punched opening.
        auto a = f.at(u - .73, .03), c = f.at(u + .73, .03);
        Vec3 rise = up * 1.71, depth = f.out * 1.6;
        f.b.triangle(a, a + rise, a + rise - depth, casing);
        f.b.triangle(c, c + rise - depth, c + rise, casing);
        f.face(u, .89, 0., 1.46, 1.75, casing);
        f.face(u, .91, .046, .91, 1.23, shadow);
        f.face(u, .91, .058, .67, 1.06, pane);
        f.b.quad(a + rise, c + rise, c + rise - depth, a + rise - depth, seam);
        f.b.triangle(a + rise, c + rise, f.at(u, 2.19), casing);
    }
}

enum class Order { inner, publicWing, arcade, palace, upper };

// One repeating French elevation, including the piano nobile and the low
// attic above it. Courtyard arcades have an open walk in front of this wall.
void elevation(Front f, double span, int bays, Order order, double h = 20.) {
    double pitch = span / bays;
    bool arcade = order == Order::arcade, fine = order == Order::upper || order == Order::palace;
    f.ledge(0., 7.81, 0., span, .43, .45, parisStone);
    f.ledge(0., 15.03, 0., span, .26, .32, cut);
    if (fine) {
        f.ledge(0., 8.26, 0., span, .16, .62, cut);
        for (int k = 0; k < 5 * bays; k++)
            f.face(((k + .5) / (5 * bays) - .5) * span, h - .69, .225, .45, .54, cut);
    }
    for (int i = 0; i < bays; i++) {
        double x = (i + .5) * pitch - .5 * span;
        double w = std::min(2.15, pitch * .40);
        auto paneColor = i % 4 == 1 ? warm : casement;
        if (arcade) {
            f.face(x, 2.36, .029, w * 1.52, 7.2, shadow);
            sash(f.move(x, -.89, .04), w * 1.12, 6.42, soot);
            for (double u : {-1., 1.}) {
                f.face(x + u * .61, 1.01, .19, 1.02, 1.75, {0x57483c});
                f.face(x + u * .61, 3.01, .20, 1.02, 1.77, {0x463933});
            }
            f.face(x, 4.92, .19, w * .995, .92, paneColor);
            archHead(f.move(x, 5.61, .067), w * .55, soot);
            continue;
        } else if (order != Order::upper) {
            sash(f.move(x, 1.17), w, 4.98, paneColor, fine || order == Order::publicWing);
            if (fine) {
                archHead(f.move(x, 6.18), w * .54, soot);
                f.ledge(x, 1., .0, w + .51, .17, .23, cut);
            }
        }
        sash(f.move(x, 8.99), w, 4.01, i % 3 == 0 ? warm : casement, true);
        if (fine) {
            f.ledge(x, 8.81, 0., w + .61, .21, .33, cut);
            if (i % 2 == 0 || order == Order::upper)
                pediment(f.move(x, 13.39, .13), w * 1.54, .78, .218);
            else
                f.ledge(x, 13.37, 0., w * 1.58, .27, .56, cut);
        } else if (order == Order::publicWing) {
            f.face(x, 13.31, .114, w * 1.4, .34, cut);
            f.face(x, 8.79, .135, w * 1.36, .26, cut);
        }
        sash(f.move(x, 16.11), w * .73, 2.18, i % 5 == 1 ? warm : casement, fine);
        if (fine) {
            f.face(x - .5 * pitch, 12.1, .04, .71, 6.8, parisStone);
            f.face(x - .5 * pitch, 12.1, .08, .38, 6.8, cut);
        }
    }
}

// A gallery has two occupied sides. Court façades carry actual stone
// arcades in front of a second, recessed row of doors.
void gallery(Builder& b, Vec3 p, double w, double d, int bays, Vec3 n, Order front, Order rear,
             bool roof = true, bool alongX = true) {
    bool arc = front == Order::arcade;
    Vec3 base = p - n * (arc ? 1.58 : 0.);
    double depth = d - (arc ? 3.16 : 0.);
    auto span = [&](Vec3 center, double width, double tall, double thickness, Paint m) {
        b.box(center, alongX ? width : thickness, tall, alongX ? thickness : width, m);
    };
    span(base + up * 6.65, w, 26.7, depth, parisStone);
    elevation({b, base + n * (.5 * depth), n}, w, bays, front);
    elevation({b, p - n * (.5 * d), n * (-1.)}, w, bays, rear);
    if (arc) {
        Front f{b, p + n * (d * .5), n};
        span(p + up * 13.97 + n * (.5 * d - 1.49), w, 11.92, 3.12, parisStone);
        double pitch = w / bays, gap = pitch * .618;
        for (int i = 0; i < bays; i++) {
            double x = (i + .5) * pitch - .5 * w;
            vault(f.move(x, 0.), gap, 5.2, 8.13, 1.48, 8);
            if (i) {
                double a = x - .5 * pitch;
                f.rib(a, 2.213, -.74, pitch - gap, 11.834, 1.48, parisStone);
                f.ledge(a, 5.17, 0., pitch - gap + .29, .285, .295, cut);
                f.rib(a, 1.96, .047, .63, 6.17, .28, honey);
                column(b, f.at(a, -.88, .55), 8.6, .344);
            }
        }
        for (double s : {-1., 1.})
            f.rib(s * (w * .5 - .25 * (pitch - gap)), 2.213, -.74, (pitch - gap) * .5, 11.834, 1.48,
                  parisStone);
        elevation(f.move(0., 0., .089), w, bays, Order::upper);
        for (int j = 0; j <= bays; j++) {
            double u = (double(j) / bays - .5) * w;
            auto foot = f.at(u, 8.31, .66);
            b.box(foot + up * .26, .97, .56, .92, cut);
            finial(b, foot + up * .5, 1.99, j);
        }
    }
    cornice(b, p + up * 20., alongX ? w : d, alongX ? d : w);
    if (roof) {
        mansard(b, p + up * 20.26, alongX ? w : d, alongX ? d : w, 4.86, pewter);
        if (front != Order::inner)
            dormers({b, p + n * (.5 * d - .22) + up * 20.33, n}, w * .94, bays, pewter);
        for (int i = 1; i < bays; i += 2) {
            auto v = p + up * 21. + cross(up, n) * ((double(i) / bays - .5) * w) + n * (.5 * d - 2.69);
            chimney(b, v, 4.5, 1.34);
        }
    } else
        span(p + up * 20.16, w - .14, .23, d - .14, pewter);
}

// A slate pavilion rises considerably above the link galleries. The
// middle pavilion on each wing has a curving roof and a sculpted pediment.
// The corner blocks carry steep hipped roofs with large framed lunettes.
void pavilionRoof(Builder& b, Vec3 p, double w, double d, bool curved) {
    double h = curved ? 10.1 : 12.7;
    if (curved) {
        double a = 1.;
        for (int i = 0; i < 5; i++) {
            double t = double(i + 1) / 5.;
            double k = .335 + .665 * std::sqrt(1. - t * t);
            auto q = p + up * (i * h / 5.), e = q + up * (h / 5.);
            b.taper(q, e, a * w, a * d, k * w, k * d, slate);
            for (double x : {-.5, .5})
                for (double z : {-.5, .5}) {
                    Vec3 diag{w * x, 0., d * z};
                    b.beam(q + diag * a, e + diag * k, .59, .58, seam);
                    Vec3 lead{w * x * .53, 0., d * z};
                    b.beam(q + lead * a, e + lead * k, .125, .09, pewter);
                }
            a = k;
        }
        b.box(p + up * h, w * .38, .43, d * .38, seam);
        b.box(p + up * (h + .42), w * .32, .52, d * .32, slate);
        for (double x : {-2.6, 0., 2.6})
            b.tube(p + Vec3{x, h + .46, 0.}, p + Vec3{x, h + 1.67, 0.}, .09, brass, 6, true);
    } else {
        b.taper(p, p + up * h, w, d, w * .56, d * .56, slate);
        b.box(p + up * h, w * .56 + .62, .72, d * .56 + .62, slate);
        b.box(p + up * (h + .43), w * .56 + .97, .16, d * .56 + .97, seam);
        for (double x : {-.5, .5})
            for (double z : {-.5, .5}) {
                Vec3 a{x * w, 0., z * d};
                b.beam(p + a, p + a * .56 + up * h, .54, .42, seam);
                chimney(b, p + a * .624, h + .55, 1.83);
            }
    }
    for (auto n : {east, south, west, north}) {
        auto r = n.z == 0. ? w : d;
        for (double sign : {-1., 1.}) {
            auto a = p + n * (r * .5) + cross(up, n) * (sign * 5.12);
            if (!curved)
                b.beam(a, p + (a - p) * .56 + up * h, .13, .13, seam);
            Front f{b, a + up * (curved ? 4.2 : 6.46) - n * (curved ? .59 : 2.45), n};
            b.tube(f.at(0., 0., -.71), f.at(0., 0., .26), .49, seam, 8, true);
            b.tube(f.at(0., 0., .27), f.at(0., 0., .36), .29, soot, 8, true);
        }
    }
}

void pavilion(Builder& b, Vec3 p, Vec3 n, bool curved = false, double w = 22., double d = 24.) {
    double h = curved ? 25.35 : 21.25;
    b.box(p + up * ((h - 7.) * .5), w, h + 7., d, parisStone);
    for (double belt : {7.86, 15.11, 19.74}) {
        b.box(p + up * (belt - .25), w + .43, .29, d + .43, honey);
        b.box(p + up * belt, w + .91, .32, d + .91, cut);
    }
    cornice(b, p + up * h, w, d);
    pavilionRoof(b, p + up * (h + .24), w - .25, d - .25, curved);
    for (Vec3 side : {n, cross(up, n), n * (-1.), cross(n, up)}) {
        double r = side.z == 0. ? w : d, span = side.z == 0. ? d : w;
        Front f{b, p + side * (r * .5), side};
        bool important = dot(n, side) > .9;
        for (int j = -1; j <= 1; j++) {
            double x = j * .308 * span;
            bool central = j == 0;
            auto a = f.move(x, 0.);
            if (central) {
                a.face(0., 1.8, .024, 3.98, 7.2, soot);
                sash(a.move(0., -1.61, .043), 3.61, 6.94, pane);
                archHead(a.move(0., 5.41, .089), 1.99, soot);
                a.ledge(0., 5.54, .17, 4.52, .29, .34, cut);
            } else {
                sash(a.move(0., -.45), 2.34, 4.2, pane);
                a.ledge(0., 4., 0., 3.43, .34, .36, cut);
                b.tube(a.at(0., 5.97), a.at(0., 5.97, .21), 1.11, honey, 12, true);
                b.tube(a.at(0., 5.97, .21), a.at(0., 5.97, .25), .78, soot, 12, true);
            }
            sash(a.move(0., 8.72), central ? 2.77 : 2.21, 4.6, (j == -1) ? casement : warm);
            if (central)
                archHead(a.move(0., 13.36), 1.47, soot);
            else
                pediment(a.move(0., 13.74, .12), 3.38, .74, .31);
            a.ledge(0., 8.34, 0., 4.27, .32, .49, cut);
            sash(a.move(0., 16.46), curved ? 2.13 : 1.54, 2.61, pane);
            if (curved) {
                sash(a.move(0., 20.13), 2.57, 3.12, pane);
                archHead(a.move(0., 23.24), 1.35, soot);
            }
        }
        for (double u : {-.449, -.182, .182, .449}) {
            double x = u * span;
            f.ledge(x, 10.21, 0., .88, 17.79, .33, honey);
            f.ledge(x, 12.24, .32, .61, 6.68, .27, cut);
            for (double y : {7.56, 14.48, 19.26})
                f.ledge(x, y, .22, 1.27, .48, .51, cut);
            if (important) {
                for (double y : {-.83, 8.24})
                    column(b, f.at(x, y, .86), (y > 0 ? 6.71 : 8.68), .43);
                if (curved)
                    finial(b, f.at(x, 20.32, .64), 4.32, int(x + 12.));
            }
        }
        if (curved) {
            pediment(f.move(0., 25.82, .04), span * .98, 4.21, 1.15, Relief::ornaments);
            for (double x : {-.41, .41}) {
                Vec3 stone = f.at(x * span, h + .12, .37);
                b.box(stone + up * .61, 1.65, 1.23, 1.64, cut);
                finial(b, stone + up * 1.22, 2.73, x < 0. ? 1 : 2);
            }
        } else {
            double width = span * .43;
            f.rib(0., h + 3.18, -1.56, width, 6.64, 3.65, parisStone);
            auto top = f.move(0., h + .63, .323);
            sash(top, 2.85, 3.92, pane);
            archHead(top.move(0., 3.92), 1.53, soot);
            for (double x : {-.405, .405}) {
                column(b, top.at(x * width, -.53, .27), 6.22, .524);
                finial(b, top.at(x * width, 6.28, .38), 2.1, x > 0. ? 2 : 1);
            }
            pediment(top.move(0., 5.91), width * 1.11, 2.47, .76, Relief::ornaments);
            finial(b, top.at(0., 8.28, .18), 1.73, 0);
        }
    }
}

// Two former open courts in Richelieu are now covered by glazed hipped
// roofs. The Denon side has a much lower rippling canopy at Cour Visconti.
void courtGlass(Builder& b, Vec3 p, double w, double d, double rise) {
    auto q = p + up * rise;
    b.taper(p, q, w, d, w * .65, d * .1, skylight);
    for (double s : {-1., 1.}) {
        for (int i = -12; i <= 12; i++) {
            double f = i / 24.;
            b.beam(p + Vec3{f * w, 0., s * d * .5}, q + Vec3{f * w * .65, 0., s * d * .05}, .089, .12,
                   pewter);
        }
        for (int i = 0; i < 6; i++) {
            double t = i / 6.;
            Vec3 a = p + Vec3{0., t * rise, d * s * (.5 - .45 * t)};
            Vec3 r = east * (w * .5 * (1. - .35 * t));
            b.beam(a - r, a + r, .087, .094, pewter);
        }
    }
}

void napoleonWing(Builder& b, bool richelieu) {
    // The upper galleries sit approximately level along each colonnade.
    // The dissimilar courtyard grades are absorbed at the backs of the wings.
    double sign = richelieu ? 1. : -1.;
    Vec3 n = south * sign;
    auto p = [&](double x, double z) {
        return Vec3{x - 14., richelieu ? -.77 : .89, richelieu ? 91. - z : z - 96.};
    };
    for (double x : {-39., 39.})
        gallery(b, p(x, 72.), 56., 20., 9, n, Order::arcade, Order::inner);
    for (double x : {-78., 0., 78.})
        pavilion(b, p(x, 72.), n, x == 0.);
    gallery(b, p(109., 72.), 40.2, 18., 7, n, Order::palace, Order::inner);
    for (double x : {-77., 0., 78., 109.}) {
        double span = richelieu ? 43. - x * .096 : 42.;
        double width = x == 109. ? 14. : 19.;
        gallery(b, p(x, 82. + span * .5), span, width, 7, x < 0. ? west : east,
                x < 0. ? Order::arcade : Order::inner, Order::inner, true, false);
    }
    if (richelieu) {
        courtGlass(b, p(-38.5, 105.) + up * 16.3, 58.8, 46., 4.87);
        courtGlass(b, p(39., 99.7) + up * 16.3, 59.3, 35.71, 4.);
    } else {
        for (int j = 0; j < 8; j++)
            for (int i = 0; i < 12; i++) {
                auto v = [&](int u, int z) {
                    double height =
                        4.1 + 1.12 * std::sin(.65 * u - .492 * z) + .91 * std::cos(.69 * z - .26 * u);
                    return p(13. + u * 4.5, 85. + z * 4.76) + up * height;
                };
                constexpr Paint mesh{0xb39b6c, steel};
                b.triangle(v(i, j), v(i, j + 1), v(i + 1, j + 1), mesh);
                b.triangle(v(i, j), v(i + 1, j + 1), v(i + 1, j), mesh);
            }
    }
}
void richelieuWing(Builder& b) {
    napoleonWing(b, true);
}
void denonWing(Builder& b) {
    napoleonWing(b, false);
}

void dial(Front f, double r, bool glazed) {
    auto disc = [&](double offset, double depth, double k, Paint material) {
        f.b.tube(f.at(0., 0., offset * r), f.at(0., 0., (offset + depth) * r), r * k, material, 40, true);
    };
    disc(-.23, .28, 1.13, cut);
    disc(.05, .06, 1., glazed ? soot : carved);
    disc(.11, .035, .92, glazed ? Paint{0xc0bfb4} : chalk);
    disc(.145, .035, .605, glazed ? Paint{0xbfbbae, glass} : buff);
    if (glazed) {
        // Stepped stone archivolts and the bronze inner hour ring.
        auto band = [&](double radius, double depth, double width, Paint m) {
            Vec3 p = f.at(0., 0., depth * r);
            auto q = [&](int i) {
                double t = i * pi / 32.;
                return f.across * std::cos(t) + up * std::sin(t);
            };
            for (int i = 0; i < 64; i++) {
                auto a = q(i) * r, c = q(i + 1) * r;
                f.b.quad(p + a * radius, p + a * (radius + width), p + c * (radius + width), p + c * radius,
                         m);
            }
        };
        band(1.047, .06, .028, carved);
        band(.929, .111, .026, brass);
        band(.58, .185, .029, bronze);
        band(.425, .185, .015, soot);
    }
    constexpr std::string_view numerals[]{"XII", "I",   "II",   "III", "IIII", "V",
                                          "VI",  "VII", "VIII", "IX",  "X",    "XI"};
    for (int i = 0; i < 60; i++) {
        double a = pi * i / 30.;
        Vec3 dir = f.across * std::sin(a) + up * std::cos(a);
        Vec3 t = f.across * std::cos(a) - up * std::sin(a);
        if (i % 5 == 0) {
            Vec3 center = f.foot + dir * (.757 * r) + f.out * (.183 * r);
            Paint ink = glazed ? soot : shadow;
            auto word = numerals[i / 5];
            int j = 0;
            for (char glyph : word) {
                Vec3 q = center + t * ((j++ - (word.size() - 1) * .5) * .081 * r);
                if (glyph == 'I') {
                    f.b.panel(q, t * (.012 * r), dir * (.101 * r), ink);
                } else {
                    double rise = glyph == 'V' ? .021 : 0.;
                    for (double s : {-1., 1.}) {
                        Vec3 v = dir * (.101 * r) + t * (s * (.054 - rise) * r);
                        f.b.panel(q + t * (s * rise * r), t * (.009 * r), v, ink);
                    }
                }
                if (glyph == 'I')
                    for (double s : {-1., 1.})
                        f.b.panel(q + dir * (.103 * r * s), t * (.029 * r), dir * (.008 * r), ink);
            }
            if (glazed)
                f.b.panel(f.at(0., 0., .19 * r) + dir * (.34 * r), t * (.008 * r), dir * (.268 * r), soot);
        } else
            f.b.panel(f.at(0., 0., .166 * r) + dir * (.93 * r), t * (.006 * r), dir * (.022 * r), brass);
    }
    clockHands(f.b, f.at(0., 0., .196 * r), f.out, .895 * r, glazed ? 0x241f21 : 0x4f4535);
    disc(.18, .153, .066, brass);
}

// Three openings with clear spans instead of a dark texture. The same
// tunnel convention serves the Sully pavilion and the river gateway.
void passages(Front f, double w, double d, double h, double center, double side, double spacing,
              double drop = 1.82) {
    double a = center * .5, inner = spacing - side * .5, outer = spacing + side * .5;
    vault(f, center, h - center * .5 - .68, h, d, 12);
    for (double s : {-1., 1.}) {
        auto pier = [&](double lo, double hi) {
            f.rib(s * (lo + hi) * .5, (h - 6.) * .5, -d * .5, hi - lo, h + 6., d, parisStone);
        };
        pier(a, inner);
        pier(outer, .5 * w);
        vault(f.move(s * spacing, 0.), side, h - side * .5 - drop, h, d);
    }
}

void horloge(Builder& b) {
    Vec3 p{-72., .76, 0.};
    Front portal{b, p + west * 13., west};
    passages(portal, 21., 26., 8.27, 4.22, 3.58, 6.02);
    b.box(p + up * 18.125, 26., 19.75, 21., parisStone);
    for (double y : {8.23, 15.92, 19.53, 27.89})
        cornice(b, p + up * y, 26., 21.);
    pavilionRoof(b, p + up * 28.1, 25.52, 20.72, true);
    for (Vec3 n : {east, west}) {
        Front f{b, p + n * 13., n};
        for (int j = -1; j <= 1; j++) {
            double x = 6.08 * j;
            sash(f.move(x, 9.03), 3.01, j ? 5.61 : 4.88, j ? casement : warm);
            if (!j) {
                archHead(f.move(0., 13.98), 1.67, pane);
                dial(f.move(0., 17.61, .23), 1.44, false);
            } else {
                f.ledge(x, 14.81, 0., 3.71, .33, .4, cut);
                sash(f.move(x, 16.75), 1.52, 1.7, pane);
            }
            sash(f.move(x, 20.54), 2.61, 4.56, warm);
            archHead(f.move(x, 25.16), 1.47, soot);
        }
        for (double x : {-9.12, -3.08, 3.08, 9.12}) {
            column(b, f.at(x, -1.14, .56), 9.04, .49);
            column(b, f.at(x, 8.34, .66), 7.27, .51);
            f.ledge(x, 17.71, .0, 1.98, 3.13, .62, honey);
            f.ledge(x, 23.53, .0, 1.11, 7.54, .41, cut);
            if (n.x > 0.)
                finial(b, f.at(x, 21.07, 1.02), 5.78, int(x + 10));
            else
                column(b, f.at(x, 19.94, .83), 7.48, .45);
        }
        pediment(f.move(0., 28.31, .09), 21.21, 4., 1.39, Relief::ornaments);
        pediment(f.move(0., 28.41, 1.56), 12.11, 2.12, .32);
    }
    b.tube(p + up * 38., p + up * 45.09, .064, bronze, 6, true);
    // A tricolour in three folds on the roof flagstaff.
    constexpr Paint colours[]{{0x19295b}, {0xeae5d9}, {0xb42838}};
    for (int i = 0; i < 6; i++) {
        auto v = [&](int j) { return p + Vec3{std::sin(j * 1.56) * .31, 44.92 - .1 * j, j * .62}; };
        Vec3 a = v(i), c = v(i + 1);
        b.quad(a, c, c - up * 2.44, a - up * 2.44, colours[i / 2]);
        b.quad(c, a, a - up * 2.44, c - up * 2.44, colours[i / 2]);
    }
}

void colonnade(Builder& b) {
    // The paired columns stand away from the eastern wall. The centre
    // projects into the moat and carries the large triangular pediment.
    for (double s : {-1., 1.}) {
        Vec3 p{69., 0., s * 38.95};
        b.box(p + up * 7.3, 15.8, 29.6, 55.9, parisStone);
        b.box(p + Vec3{2.32, .32, 0.}, 20.7, 14.92, 55.91, honey);
        Front upper{b, p + east * 7.9, east};
        Front lower{b, p + east * 12.67, east};
        for (int i = -4; i <= 4; i++) {
            double z = i * 6.18;
            sash(lower.move(z, 2.21), 1.97, 3.81, pane);
            archHead(lower.move(z, 6.11), 1.04, soot);
            sash(upper.move(z, 9.21), 2.57, 7.83, casement);
            if (i != 0) {
                double pair = (i - (i > 0 ? .5 : -.5)) * 6.98;
                for (double offset : {-1.16, 1.16})
                    column(b, upper.at(pair + offset, 8.22, 3.21), 12.5, .717);
            }
        }
        lower.ledge(0., 7.89, 0., 55.89, .78, .54, cut);
        lower.rib(0., 21.69, -2.19, 55.94, 2.07, 5.81, parisStone);
        elevation({b, p + west * 7.9, west}, 55.89, 9, Order::palace);
        cornice(b, p + Vec3{2.42, 22.91, 0.}, 20.77, 55.96);
        b.box(p + Vec3{2.42, 23.26, 0.}, 20.76, .46, 55.96, pewter);
    }
    Front g{b, {84., 0., 0.}, east};
    for (double s : {-1., 1.})
        g.rib(s * 7.23, 2.97, -11.5, 7.56, 19.73, 23., parisStone);
    vault(g, 6.9, 6.77, 12.71, 23., 16);
    g.rib(0., 17.71, -11.5, 22.03, 10.22, 23., parisStone);
    // Full-height piers either side of the arch. The order stands
    // clear of the doorways and is paired around the central frieze.
    for (double s : {-1., 1.}) {
        double x = s * 7.24;
        g.ledge(x, 8.19, .01, 7.56, .72, .92, cut);
        g.ledge(x, .61, .07, 7.46, .56, .44, cut);
        for (double u : {4.13, 5.32, 9.24, 10.45})
            column(b, g.at(s * u, 8.53, .88), 12.27, .491);
        sash(g.move(x, .39), 2.33, 4.44, soot);
        g.ledge(x, 5.19, .04, 2.88, .24, .42, cut);
        g.ledge(x, 6.56, .06, 2.49, 1.92, .23, honey);
        g.ledge(x, 6.54, .26, 2.16, 1.59, .15, cut);
        sash(g.move(x, 9.18), 2.13, 4.36, pane);
        pediment(g.move(x, 13.94, .08), 2.97, .83, .46);
        auto v = g.at(x, 17.51, .06);
        b.tube(v, v + east * .19, 1.16, buff, 16, true);
        b.tube(v + east * .16, v + east * .28, .93, honey, 16, true);
        b.tube(v + east * .26, v + east * .41, .63, cut, 12, true);
        for (int i = 2; i <= 10; i++)
            g.face(x, .74 * i, .04, 7.47, .03, carved);
    }
    g.ledge(0., 19.74, .02, 22.17, .231, .49, cut);
    g.ledge(0., 20.71, .04, 22.31, .39, 1.58, cut);
    g.ledge(0., 17.76, .03, 6.47, 2.84, .27, cut);
    g.ledge(0., 17.74, .29, 5.87, 2.31, .12, honey);
    g.ledge(0., 17.74, .42, 5.46, 1.92, .09, cut);
    g.ledge(0., 15.49, .08, 6.57, .39, .42, cut);
    g.ledge(0., 13.23, .04, 6.64, 3.63, .18, honey);
    sculptedRelief(g.move(0., 11.41, .24), 6.51, 3.21, 3);
    for (int i = -11; i <= 11; i++)
        g.ledge(i * .938, 21.38, .33, .52, .341, .31, parisStone);
    cornice(b, {72.5, 22.93, 0.}, 22.97, 22.33);
    pediment(g.move(0., 23.36, .23), 24.72, 4.91, 1.58, Relief::figures);
}

void courCarree(Builder& b) {
    horloge(b);
    colonnade(b);
    for (double sign : {-1., 1.}) {
        // North and river façades. The recessed central gateway is a
        // continuous walking line through the palace and across the court.
        auto n = south * sign;
        double y = -sign * 2.76;
        Front f{b, {0., y, 84. * sign}, n};
        for (double s : {-1., 1.}) {
            gallery(b, {s * 38., y, 72. * sign}, 47.92, 21.93, 8, n, Order::publicWing, Order::palace, false);
            Vec3 corner{72. * s, y, 72. * sign};
            b.box(corner + up * 7.98, 22.8, 30.6, 22.71, parisStone);
            for (auto dir : {n, east * s})
                elevation({b, corner + dir * (dir.x == 0. ? 11.355 : 11.4), dir}, 22.7, 4, Order::publicWing,
                          22.61);
            cornice(b, corner + up * 23.24, 22.98, 22.85);
            b.box(corner + up * 23.57, 22.76, .49, 22.48, pewter);
        }
        vault(f, 5.24, 5.34, 8.47, 23., 12);
        for (double s : {-1., 1.}) {
            f.rib(8.44 * s, .74, -11.5, 11.64, 15.46, 23., parisStone);
            for (int j = 0; j < 2; j++)
                sash(f.move(s * (6.11 + 4.78 * j), .72), 2.09, 5.23, pane);
        }
        f.rib(0., 15.46, -11.5, 28.52, 14.14, 23., parisStone);
        for (int j = -2; j <= 2; j++) {
            sash(f.move(5.29 * j, 9.01), 2.57, 4.74, casement);
            f.ledge(5.29 * j, 16.52, .02, 2.95, 2.21, .185, honey);
        }
        for (double u : {-12.48, -2.44, 2.44, 12.48}) {
            column(b, f.at(u, 8.21, .57), 12.65, .63);
        }
        for (double h : {7.88, 20.91, 22.18})
            f.ledge(0., h, 0., 28.97, .58, 1.02, cut);
        pediment(f.move(0., 22.69, .11), 29.32, 5.53, 1.22, Relief::ornaments);
        f.b.box(f.at(0., 22.68, -11.51), 28.48, .42, 22.82, pewter);
        auto inner = Front{b, f.at(0., 0., -23.), n * (-1.)};
        for (int j = -2; j <= 2; j++) {
            sash(inner.move(j * 5.3, 9.), 2.1, 4.31, warm);
            sash(inner.move(j * 5.3, 16.), 1.87, 2.49, pane);
        }
        // The west side of the court flanks the clock on both sides.
        gallery(b, {-71., .78, sign * 35.97}, 51., 19.8, 9, west, Order::palace, Order::palace, true, false);
        Front lescot{b, {-61.1, .78, sign * 35.97}, east};
        for (int i = -4; i <= 4; i++) {
            double x = i * 51. / 9.;
            double u = x - 51. / 18.;
            column(b, lescot.at(u, 8.37, .37), 6.69, .341);
            lescot.ledge(u, 4.09, .03, .661, 7.17, .39, parisStone);
            lescot.ledge(u, 6.17, .27, 1.19, .28, .39, cut);
            lescot.ledge(u, 16.98, .02, .638, 3.76, .39, parisStone);
            lescot.ledge(u, 18.64, .33, .89, .367, .31, cut);
            if (i % 3 == 0)
                pediment(lescot.move(x, 19.14, .04), 5.46, 1.74, .49, Relief::ornaments);
        }
    }
    // The low reflecting basin is fitted to the visible court grade.
    Vec3 p{.0, .46, 0.};
    for (int i = 0; i < 36; i++) {
        auto v = [&](int j, double r) {
            auto t = ring(j * pi / 18., r);
            return p + t - up * (.046 * t.z);
        };
        auto a = v(i, 8.46), c = v(i + 1, 8.46);
        b.triangle(p, a, c, {0x40514d, glass});
        b.quad(a, v(i, 9.17), v(i + 1, 9.17), c, cut);
        b.quad(v(i, 9.17), v(i, 9.17) - up * 2., v(i + 1, 9.17) - up * 2., v(i + 1, 9.17), honey);
    }
}

// The axes of these galleries diverge toward the west. The riverfront
// gateway lines up with the Pont du Carrousel road, and the other opens
// onto Rue de Rivoli. A separate narrow entrance sits in the Flore arm.
void galleryGate(Builder& b, Vec3 p, bool river) {
    double width = river ? 41. : 47.;
    double depth = river ? 17.48 : 22.02;
    auto f = Front{b, p + south * (depth * .5), south};
    passages(f, width, depth, 11.78, river ? 10.13 : 9., river ? 8.03 : 7.6, river ? 10.33 : 11.29);
    f.rib(0., 16.22, -depth * .5, width, 9.07, depth, parisStone);
    for (double y : {11.64, 20.61})
        cornice(b, p + up * y, width, depth);
    mansard(b, p + up * 20.92, width, depth, 4.77, slate);
    for (Vec3 n : {south, north}) {
        Front arch{b, p + n * (depth * .5), n};
        for (int j = -3; j <= 3; j++) {
            double x = j * 5.38;
            sash(arch.move(x, 12.52), 2.16, 4.68, j % 3 == 0 ? warm : pane);
            pediment(arch.move(x, 17.56, .16), 3.12, .71, .36);
        }
        for (double s : {-1., 1.}) {
            double pos = river ? 16.55 : 18.31;
            auto a = arch.at(pos * s, 0., 1.19);
            b.box(a + up * 4.41, 2.94, 14.22, 2.51, parisStone);
            for (double offset : {-1.02, 1.02})
                column(b, a + Vec3{offset, -.9, 1.22 * n.z}, 12.29, .57);
            b.box(a + up * 11.47, 4.36, .95, 3.68, cut);
            finial(b, a + up * 11.96, 3.23, s > 0. ? 1 : 2);
        }
        dormers(arch.move(0., 21.07, -.02), width * .86, 7);
    }
}

void longWing(Builder& b, bool river) {
    double start = river ? -234.7 : -223.5, gate = river ? -9.42 : .88;
    Vec3 n = river ? south : north;
    double y = river ? .41 : -1.24;
    auto p = [&](double x) { return Vec3{x, y, river ? .37 : 3.29}; };
    pavilion(b, p(start), west, false, 25., 29.);
    galleryGate(b, p(gate), river);
    auto block = [&](double lo, double hi, double thick, int bays, bool rearArc = false) {
        gallery(b, p((lo + hi) * .5), hi - lo, thick, bays, rearArc ? n * (-1.) : n,
                rearArc ? Order::arcade : Order::publicWing, Order::publicWing);
    };
    double edge = gate - (river ? 20.49 : 23.49);
    if (river) {
        // The garden-side return of the Galerie du Bord de l'eau has
        // a much deeper arcaded front than the adjoining river gallery.
        block(start + 12.48, -125.9, 19.2, 18);
        gallery(b, p(-92.97) + north * 5.82, 65.96, 30.72, 12, north, Order::arcade, Order::publicWing);
        block(-60.03, edge, 17.71, 6);
        for (double x : {-125.91, -60.07}) {
            auto c = p(x) + north * 5.82;
            b.box(c + up * 7.21, 3.59, 27.02, 31.45, honey);
            cornice(b, c + up * 20.74, 3.61, 31.48);
            finial(b, c + up * 20.99 + north * 14., 2.43, 1);
        }
    } else
        block(start + 12.48, edge, 18.95, 35);
    double split = river ? 112. : 105.;
    block(gate + (river ? 20.49 : 23.49), split, river ? 15.81 : 20.31, 17);
    block(split, river ? 244. : 231., river ? 15.77 : 20.34, 22);
    // End screens close the galleries against their transverse wings.
    double finish = river ? 244. : 231.;
    auto end = p(finish);
    elevation({b, end, east}, river ? 15.71 : 20.21, 3, Order::publicWing);
    if (!river) {
        for (double u : {57., 145., 224.}) {
            auto point = p(u) - north * 4.54;
            b.box(point + up * 7.86, 10.24, 25.25, 18.82, honey);
            cornice(b, point + up * 20.46, 10.25, 18.83);
            elevation({b, point + south * 9.41, south}, 10.24, 2, Order::publicWing);
        }
    }
}

void flore(Builder& b) {
    longWing(b, true);
}
void marsan(Builder& b) {
    longWing(b, false);
}

// Bronze quadriga. The narrow gaps under the four horses and between
// their necks read in silhouette, even when the wheel spokes disappear.
void quadriga(Front f, double scale, Paint finish = bronze) {
    auto v = [&](double x, double y, double z) { return f.at(x * scale, y * scale, z * scale); };
    auto rod = [&](Vec3 a, Vec3 c, double r, Paint p) { f.b.tube(a, c, r * scale, p, 6); };
    for (double x : {-1.48, -.49, .49, 1.48}) {
        const bool forward = x < 0.;
        auto horse = [&](double y, double z) { return v(x, y, z); };
        auto front = horse(1.46, 1.14), back = horse(1.31, -.35);
        rod(front, back, .415, finish);
        rod(front, horse(2.44, 1.35), .241, finish);
        rod(horse(2.48, 1.29), horse(2.26, 1.81), .198, finish);
        rod(back, horse(.55, -.85), .116, finish);
        for (double t : {-.19, .19}) {
            auto p = v(x + t, 1.34, .99);
            bool lifted = (t > 0.) == forward;
            auto q = v(x + t, lifted ? .96 : .71, lifted ? 1.61 : 1.28);
            rod(p, q, .117, finish);
            rod(q, v(x + t, lifted ? .57 : 0., lifted ? 1.36 : 1.18), .079, finish);
            rod(v(x + t, 1.21, -.26), v(x + t, 0., t > 0. ? -.71 : .26), .127, finish);
        }
    }
    for (double side : {-1., 1.}) {
        auto center = v(side * 1.09, .69, -1.33);
        f.b.tube(center, center + f.across * (.26 * side * scale), .64 * scale, finish, 12, true);
    }
    f.rib(0., .69 * scale, -1.31 * scale, 2.13 * scale, .54 * scale, 1.79 * scale, finish);
    finial(f.b, v(0., .95, -1.37), 2.28 * scale, 1, finish);
    for (double s : {-1., 1.})
        rod(v(0., 2.28, -1.32), v(.56 * s, 2.07, -.42), .11, finish);
}

void carrousel(Builder& b) {
    constexpr Paint roseStone{0xc88b75, ashlar};
    Front face{b, {3.65, .13, 0.}, east};
    passages(face, 23., 7.3, 11.53, 6.35, 2.86, 7.29, 4.2);
    b.box({0., 13.43, 0.}, 7.36, 3.66, 23., parisStone);
    b.box({0., 15.99, 0.}, 7.23, 1.38, 17.27, cut);
    for (double y : {11.43, 15.34, 16.65})
        cornice(b, up * y, 7.49, y > 16. ? 17.3 : 23.04);
    for (auto n : {east, west}) {
        Front f{b, n * 3.65, n};
        for (double x : {-9.92, -4.42, 4.42, 9.92}) {
            auto p = f.at(x, 0., 1.23);
            b.box(p + up * .44, 1.91, 4.22, 2.36, cut);
            b.box(p + up * 2.47, 2.14, .47, 2.64, buff);
            column(b, p + up * 2.69, 8.64, .64, roseStone);
            b.box(p + up * 11.59, 2.18, 1.02, 2.87, cut);
            finial(b, p + up * 12.13, 2.92, int(x + 12.), chalk);
        }
        for (double x : {-7.17, 7.17}) {
            f.ledge(x, 9.46, .01, 4.39, 2.52, .18, cut);
            f.face(x, 9.46, .23, 3.97, 2.22, roseStone);
            for (int j = -3; j <= 3; j++)
                finial(b, f.at(x + .51 * j, 8.63, .31), 1.33 + (j & 1) * .28, j + 3, carved);
        }
        for (double x : {-9.92, -4.42, 4.42, 9.92}) {
            f.ledge(x, 11.91, .02, 2.07, .36, 2.86, parisStone);
            for (int i = -1; i <= 1; i++)
                f.face(x + .36 * i, 6.85, 1.89, .048, 7.23, carved);
        }
        for (int j = -19; j <= 19; j++)
            f.ledge(j * .589, 14.92, .23, .34, .29, .28, cut);
        for (double s : {-1., 1.}) {
            f.ledge(s * 7.41, 13.51, .07, 3.17, 2.58, .33, honey);
            f.ledge(s * 7.41, 13.48, .37, 2.89, 2.26, .18, cut);
        }
        f.ledge(0., 13.54, .11, 8.81, 2.52, .19, honey);
        for (int i = 0; i < 5; i++)
            f.face(0., 12.82 + i * .31, .36, 6.81 - .52 * (i & 1), .087, carved);
        for (double x : {-8.17, 8.17})
            pediment(f.move(x, 14.87, .13), 4.08, .61, .26, Relief::ornaments);
    }
    quadriga({b, {0., 16.92, 0.}, east}, .89);
    for (double s : {-1., 1.}) {
        auto foot = Vec3{0., 16.9, s * 2.66};
        finial(b, foot, 2.68, 2, brass);
        b.taper(foot + up * 1.33, foot + up * 3. + west * .97, .75, .3, 1.36, .21, brass);
    }
}

// Cast iron gaslamp profile with a square lantern. Light comes only from
// the glazing. Below-grade feet absorb small differences in tile height.
void lantern(Builder& b, Vec3 p, double scale = 1.) {
    constexpr Paint enamel{0x2a3231, steel}, diffuser{0xffcc89, lamp};
    auto h = [&](double y) { return p + up * (scale * y); };
    auto shape = [&](double a, double c, double w, double z, Paint colour) {
        b.taper(h(a), h(c), w * scale, w * scale, z * scale, z * scale, colour);
    };
    shape(-1.36, .11, .65, .65, enamel);
    shape(.11, .33, .67, .49, enamel);
    b.tube(h(.33), h(1.34), .177 * scale, enamel);
    b.tube(h(1.32), h(4.86), .079 * scale, enamel);
    for (double v : {1.35, 4.36, 4.7})
        shape(v - .13, v + .07, .3, .23, enamel);
    shape(4.81, 5.05, .17, .49, enamel);
    shape(5.05, 5.74, .39, .54, diffuser);
    for (double a : {-1., 1.})
        for (double c : {-1., 1.}) {
            auto r = Vec3{a, 0., c} * scale;
            b.beam(h(5.01) + r * .199, h(5.79) + r * .28, .047 * scale, .045 * scale, enamel);
        }
    shape(5.72, 5.84, .69, .77, enamel);
    shape(5.84, 6.06, .77, .13, enamel);
    shape(6.05, 6.32, .14, .052, enamel);
}

void hedgerow(Builder& b, Vec3 a, Vec3 c, double h, double w) {
    constexpr Paint leaf[]{{0x545c31}, {0x4e5827}, {0x535c29}, {0x51582a}};
    auto v = unit(c - a);
    Vec3 edge = unit(cross(v, up)) * (w * .5);
    int n = std::max(2, int(length(c - a) * .66));
    auto section = [&](int j) {
        double tip = h + .022 * std::sin(6.82 * j + c.z) + .036 * std::cos(2.71 * j + a.x);
        return a + (c - a) * (double(j) / n) + up * tip;
    };
    auto previous = section(0);
    for (int j = 1; j <= n; j++) {
        auto next = section(j), base = up * (h + 1.08);
        b.quad(previous - edge, previous + edge, next + edge, next - edge, leaf[(j * 3 + 1) % 4]);
        b.quad(previous + edge, previous + edge - base, next + edge - base, next + edge, {0x546039});
        b.quad(previous - edge, next - edge, next - edge - base, previous - edge - base, {0x495330});
        if (j == 1)
            b.panel(previous - base * .5, edge, base * .5, leaf[1]);
        if (j == n)
            b.panel(next - base * .5, edge * (-1.), base * .5, leaf[0]);
        previous = next;
    }
}

void carrouselGarden(Builder& b) {
    // The top face of the inverted pyramid in the traffic island, ringed
    // by grass and two squares of tightly clipped hedging.
    auto grade = [](Vec3 p) { return p + up * (.24 - .047 * p.z); };
    auto v = [&](double a, double r) { return grade(ring(a, r)); };
    for (int i = 0; i < 64; i++) {
        double t = pi * i / 32., s = pi * (i + 1) / 32.;
        b.triangle(grade({}), v(t, 28.64), v(s, 28.64), {0x50562f});
        b.quad(v(t, 28.64), v(t, 29.1), v(s, 29.1), v(s, 28.64), buff);
        auto u = v(t, 29.1), q = v(s, 29.1);
        b.quad(u, u - up * 1.3, q - up * 1.3, q, honey);
    }
    for (int i = 0; i < 4; i++) {
        auto n = ring(pi * i / 2.), t = cross(up, n);
        auto a = n * 8.75;
        b.triangle(grade({}) + up * .12, grade(a - t * 8.75) + up * .12, grade(a + t * 8.75) + up * .12,
                   skylight);
        for (double r : {10.45, 18.28}) {
            auto p = r < 15 ? n : ring(pi * i / 2. + pi * .25);
            auto edge = cross(up, p) * r;
            hedgerow(b, grade(p * r + edge), grade(p * r - edge), .54, .91);
        }
        auto start = grade(a + t * 8.75) + up * .146;
        auto end = grade(a - t * 8.75) + up * .146;
        b.beam(start, end, .31, .17, buff);
        if (i < 2)
            b.beam(start, grade(n * (-8.75) - t * 8.75) + up * .146, .14, .09, seam);
        for (double k : {-.5, 0., .5}) {
            auto nearEnd = grade(n * 8.75 + t * (k * 8.75)), c = grade(n * (-8.75) + t * (k * 8.75));
            if (i < 2)
                b.beam(nearEnd + up * .146, c + up * .146, .066, .068, seam);
        }
    }
    for (double s : {-1., 1.}) {
        // Avenue toward the glass pyramid. Preserve the centreline.
        for (int i = 0; i < 5; i++)
            lantern(b, grade({46. + 7.6 * i, -.34, 13.4 * s}));
        lantern(b, grade({-43., -.26, 13.4 * s}));
        lantern(b, grade({-65., -.26, 13.4 * s}));
    }
}

// An iron and glass train shed roof. Set the arch profile independently
// of the supporting stone screen so the curved vault reads from the air.
void barrel(Front front, double w, double run, double rise, int bays, Paint glass, Paint frame) {
    constexpr int steps = 20;
    Vec3 depth = front.out * run;
    auto point = [&](int j) {
        double theta = j * pi / steps;
        return front.at(-w * .5 * std::cos(theta), rise * std::sin(theta));
    };
    for (int j = 0; j < steps; j++) {
        auto a = point(j), c = point(j + 1);
        front.b.quad(a, c, c - depth, a - depth, glass);
        front.b.beam(a, a - depth, .13, .19, frame);
        front.b.triangle(front.foot, c, a, glass);
        front.b.triangle(front.foot - depth, a - depth, c - depth, glass);
        for (int i = 0; i <= bays; i++) {
            auto v = depth * (-double(i) / bays);
            front.b.beam(a + v, c + v, .17, .21, frame);
        }
    }
}

// Cast lettering on the two stone cartouches. Each pair gives a
// point on the same 4-by-6 cap grid. A space lifts the stroke.
void railwayName(Front f) {
    constexpr std::string_view letters[]{"00063645433404",
                                         "002640 1343",
                                         "00063645433404 2440",
                                         "0646 2620 0040",
                                         "4536160504133342413001",
                                         "1343",
                                         "100105163645413010",
                                         "00063645433404 2440",
                                         "060040",
                                         "46060040 0343",
                                         "002640 1343",
                                         "00064046",
                                         "4536160504133342413001"};
    double x = -3.55;
    for (auto glyph : letters) {
        bool stroke = false;
        Vec3 a{};
        for (size_t i = 0; i < glyph.size();) {
            if (glyph[i] == ' ') {
                stroke = false;
                i++;
                continue;
            }
            auto c = f.at(x + .098 * (glyph[i] - '0'), (glyph[i + 1] - '0') * .104);
            if (stroke) {
                auto right = unit(cross(c - a, f.out));
                f.b.panel((c + a) * .5, right * .033, (c - a) * .55, soot);
            }
            a = c;
            stroke = true;
            i += 2;
        }
        x += .562;
    }
}

void orsayClock(Builder& b, Vec3 p) {
    constexpr double w = 21., d = 23.4;
    b.box(p + up * 8.63, w, 27.34, d, cut);
    Front f{b, p + north * (d * .5), north};
    for (double h : {3.28, 13.12, 20.81, 22.29})
        cornice(b, p + up * h, w, d);
    b.taper(p + up * 22.52, p + up * 31.4, w, d, 10.94, 15.98, slate);
    b.box(p + up * 31.5, 11.63, .4, 16.49, seam);
    for (double y : {5.43, 5.9, 11.87, 13.74})
        f.ledge(0., y, .0, w + .33, .19, .58, y > 10. ? cut : parisStone);
    for (double s : {-1., 1.}) {
        for (double end : {-1., 1.})
            b.beam(p + Vec3{10.43 * s, 22.31, d * .5 * end}, p + Vec3{5.44 * s, 31.52, 7.92 * end}, .99, 1.16,
                   pewter);
        double x = s * 7.21;
        f.ledge(x, 7.05, .0, 2.39, 13.23, .45, parisStone);
        f.ledge(x, 7.17, .46, 1.18, 11.43, .25, cut);
        f.ledge(x, 16.12, 0., 2.72, 4.66, .48, parisStone);
        for (int j = 0; j < 20; j++)
            f.face(x, 1.4 + j * .534, .738, 2.4, .046, carved);
        for (int j = -2; j <= 2; j++) {
            auto u = p + Vec3{8.12 * s, 25.69, j * 3.1};
            auto end = u + east * (s * 1.29);
            b.tube(u, end, .49, pewter, 8, true);
            b.tube(end, end + east * (s * .07), .35, soot, 8, true);
        }
    }
    sash(f.move(0., -.4), 3.98, 4.79, soot);
    sash(f.move(0., 6.17), 4.27, 2.37, pane);
    archHead(f.move(0., 8.57), 2.33, pane);
    for (double z : {-.82, -.34, .34, .82})
        f.face(z * 1.97, 8.02, .181, .086, 3.71, bronze);
    f.ledge(0., 5.53, .03, 4.72, .56, .47, cut);
    f.ledge(0., 17.81, 0., 10.11, 9.12, .25, cut);
    // Project the arch forward of the mansard and close its rear cheek.
    auto crest = f.move(0., 21.61, .39);
    crest.face(0., -1.77, .03, 11.46, 3.56, parisStone);
    archHead(crest, 5.77, cut);
    for (int j = 0; j < 18; j++) {
        auto point = [&](int i) {
            double h = pi * i / 18.;
            return crest.at(-6.45 * std::cos(h), 6.45 * std::sin(h), .08);
        };
        auto a = point(j), c = point(j + 1);
        b.quad(a, c, c + south * 4.82, a + south * 4.82, pewter);
        b.beam(a, c, .41, .45, chalk);
    }
    dial(f.move(0., 21.17, .34), 3.91, true);
    f.ledge(0., 15.52, .28, 8.27, 1.71, .31, cut);
    railwayName(f.move(0., 15.17, .625));
    for (double s : {-1., 1.}) {
        for (double a : {.53, .78, .91})
            f.ledge(s * 7.47, 16. + 4. * a, .47, 2.74, .18, .22, buff);
        f.ledge(s * 7.47, 15.91, .47, 2.54, 1.83, .21, cut);
        for (double k : {-.54, .54}) {
            Vec3 q = f.at(s * 7.47 + k, 16., .61);
            b.tube(q, q + north * .25, .45, honey, 10, true);
            b.tube(q + north * .245, q + north * .28, .275, cut, 10, true);
        }
    }
    for (int j = 0; j < 29; j++) {
        double t = pi * (j + .5) / 29.;
        f.ledge(5.49 * std::cos(t), 21.66 + 5.55 * std::sin(t), .44, .22, .24, .24, buff);
    }
    auto tip = p + Vec3{0., 31.68, -4.83};
    b.taper(tip, tip + up * 1.16, 5.66, 4.46, 2.8, 3.48, seam);
    b.tube(tip + up * 1.16, tip + up * 1.61, 1.48, pewter, 12, true);
    b.tube(tip + up * 1.58, tip + up * 3.28, .54, seam, 10, true);
    for (int j = 0; j < 6; j++) {
        auto n = ring(j * pi / 3.);
        b.tube(tip + up * 1.78 + n * .96, tip + up * 3.45 + n * .3, .24, seam, 6, true);
    }
    b.taper(tip + up * 3.25, tip + up * 5.25, 1.11, 1.11, .14, .14, pewter);
    for (int j = -1; j <= 1; j++) {
        Vec3 v = p + Vec3{j * 3.68, 31.52, -7.82};
        b.tube(v, v + up * .85, .24, seam, 7, true);
        b.tube(v - east * .33 + up * .46, v + east * .33 + up * .46, .131, pewter, 6);
    }
}

void orsay(Builder& b) {
    // Project the repeated clock and arcade bays from the river elevation.
    // The former station hotel continues beyond the western clock.
    constexpr double pitch = 14.32;
    Vec3 front{14., -1.13, -36.51};
    Front quay{b, front, north};
    b.box(front + Vec3{0., 8.27, 10.75}, 100.38, 25.42, 21.5, cut);
    quay.ledge(0., 13.32, 0., 100.41, .42, .61, parisStone);
    quay.ledge(0., 18.88, 0., 100.43, .49, .81, cut);
    quay.ledge(0., 19.49, 0., 100.42, .24, 1.17, cut);
    for (double y : {12.94, 14.13, 17.94, 18.55})
        quay.ledge(0., y, .03, 100.42, .17, .58, buff);
    for (int j = -74; j <= 74; j++)
        quay.ledge(j * .674, 18.48, .56, .31, .53, .24, cut);
    for (double y : {24.72, 25.53})
        quay.rib(0., y, -2.32, 100.42, .06, .065, bronze);
    for (int j = -42; j <= 42; j++) {
        double x = j * 1.19;
        quay.face(x, 25.12, -2.21, .056, .78, bronze);
        if (j % 2 == 0)
            quay.face(x, 21.51, -.19, .11, .93, pewter);
    }
    b.taper(front + Vec3{0., 20.92, 10.75}, front + Vec3{0., 24.67, 10.75}, 100.41, 21.51, 100.36, 17.,
            slate);
    for (int j = -3; j <= 3; j++) {
        Front w = quay.move(pitch * j, 0.);
        Paint window{j % 2 ? 0x88978fu : 0x7a8f93u, glass};
        sash(w.move(0., 1.63), 9.76, 5.42, window, false);
        archHead(w.move(0., 7.08), 5.17, window);
        // Wedge-shaped joints radiate out of the iron window frames.
        for (int i = 0; i <= 26; i++) {
            const auto arc = [&](double a) { return w.across * std::cos(a) + up * std::sin(a); };
            double a = i * pi / 26.;
            b.panel(w.at(0., 7.08, .175) + arc(a) * 5.51, arc(a) * .35, arc(a + pi * .5) * .026, carved);
        }
        for (double s : {-1., 1.}) {
            w.face(s * 5.01, 4.37, .18, .269, 5.51, pewter);
            w.face(s * 3.28, 5.74, .194, .161, 6.95, bronze);
            for (double y : {6.9, 12.31})
                w.ledge(s * 5.33, y, .03, 1.73, .37, .32, cut);
        }
        for (int k = -5; k <= 5; k++) {
            double x = k * .92, h = 5.41 + std::sqrt(5.18 * 5.18 - x * x);
            w.face(x, 1.66 + .5 * h, .21, .102, h, bronze);
        }
        for (double h : {3.84, 5.63, 7.11, 9.11, 10.91}) {
            double width = h <= 7.11 ? 9.87 : 2. * std::sqrt(5.11 * 5.11 - (h - 7.11) * (h - 7.11));
            w.face(0., h, .23, width, .084, bronze);
        }
        // Metal and glass marquees with triangular hangers.
        w.rib(0., 2.84, 1.64, 10.1, .28, 3.51, bronze);
        for (double sign : {-1., 1.}) {
            auto e = w.at(sign * 5.18, 3.12, 3.21);
            b.beam(w.at(0., 4.63, 2.91), e, .091, .12, pewter);
            b.beam(w.at(0., 5.84), e, .086, .107, bronze);
        }
        for (double s : {-1., 1.}) {
            w.ledge(s * 6.47, 8.21, 0., .79, 11.25, .35, parisStone);
            w.ledge(s * 6.47, 12.36, .32, 1.41, .65, .51, cut);
        }
        w.ledge(0., 16.16, 0., 13.11, 3.22, .22, parisStone);
        for (double x : {-6.45, 6.45}) {
            w.ledge(x, 16.22, .22, 1.14, 3.6, .21, buff);
            w.ledge(x, 17.9, .43, 1.44, .29, .44, cut);
            w.ledge(x, 15.01, .42, 1.34, .26, .25, parisStone);
        }
        w.ledge(0., 16.24, .28, 2.56, 2.61, .58, cut);
        b.tube(w.at(0., 16.41, .87), w.at(0., 16.41, 1.06), .942, honey, 11, true);
        for (double s : {-1., 1.}) {
            auto a = w.at(0., 17.12, .61);
            for (int t = 1; t <= 8; t++) {
                auto v = w.at(s * t * .73, 17.12 - 1.48 * std::sin(t * pi / 8.), .59);
                b.tube(a, v, .133, buff, 5);
                a = v;
            }
        }
        finial(b, w.at(0., 15.13, 1.07), 3.48, j + 4, cut);
        if (j % 2 == 0)
            finial(b, w.at(0., 19.47, .73), 2.72, j + 4, buff);
        w.ledge(0., 12.3, .0, 1.14, 1.36, .74, parisStone);
    }
    for (double s : {-1., 1.})
        orsayClock(b, front + Vec3{s * 60.49, 0., 10.86});
    // A central glazed hall spans the former tracks. The low outer aisles
    // end beneath its glazed gables, screened to the west by the hotel.
    b.box({13., 7.25, 6.72}, 145.15, 24.79, 43.36, honey);
    barrel({b, {85.5, 19.5, 6.72}, east}, 42.61, 144.79, 12.56, 18, skylight, pewter);
    gallery(b, {-72.71, -.32, .07}, 73.52, 27.16, 14, west, Order::publicWing, Order::inner, true, false);
    elevation({b, {-72.73, -.32, -36.69}, north}, 26.93, 5, Order::publicWing);
    b.box({-93.73, 7.01, 6.49}, 14.78, 23.84, 36.51, parisStone);
    cornice(b, {-93.73, 18.92, 6.49}, 14.78, 36.51);
    mansard(b, {-93.73, 19.16, 6.49}, 14.78, 36.51, 3.28, slate);
    elevation({b, {-101.12, -1.26, 6.49}, west}, 36.51, 7, Order::palace);
    for (double s : {-1., 1.})
        elevation({b, {-93.73, -1.26, 6.49 + s * 18.255}, south * s}, 14.76, 3, Order::publicWing);
    gallery(b, {13., .84, 32.55}, 145., 10.29, 28, south, Order::publicWing, Order::inner);
    elevation({b, {85.575, -.7, 6.72}, east}, 43.31, 8, Order::publicWing);
}

// Pont des Arts. Seven circular steel arches, each repeated across five
// girders. The bridge is level, with steps down onto the lower quays.
void pontDesArts(Builder& b) {
    constexpr Paint cast{0x303d3a, steel}, edge{0x58625e, steel}, sand{0xb8a68f, ashlar};
    constexpr double pitch = 22., deck = 7.72;
    constexpr Paint planks[]{{0x898886}, {0x999896}, {0xa19892}, {0x938f87},
                             {0x908d8b}, {0x979592}, {0x9d9187}};
    b.box({0., deck - .16, 0.}, 11., .32, 155., cast);
    // Transverse azobé boards are broken at the joists. The ends darken
    // against their fasteners and each plank has a slightly different tone.
    constexpr int rows = 948;
    for (int i = 0; i < rows; i++) {
        double z = ((i + .5) / rows - .5) * 155.;
        for (int j = 0; j < 4; j++) {
            unsigned key = recipe(unsigned(i * 17 + j));
            auto p = Vec3{(j - 1.5) * 2.75, deck + .026, z};
            b.panel(p, south * (.474 * 155. / rows), east * 1.368, planks[key % 7]);
            if (j == 1 || j == 2) {
                double x = double(key % 11) * .012;
                b.panel(p + up * .001 + east * x + south * .029, south * .006, east * (1.35 - x), {0x797372});
            }
        }
        // Offset bolts either side of each board joint.
        if (i % 3 == 0) {
            for (double x : {-2.75, 0., 2.75})
                for (double side : {-1., 1.})
                    b.panel({x + side * .063, deck + .029, z + side * .031}, south * .014, east * .015, soot);
        }
    }
    for (double x : {-2.75, 0., 2.75})
        b.panel({x, deck + .027, 0.}, south * 77.5, east * .008, soot);
    auto stonePier = [&](double z) {
        b.box({0., .32, z}, 9.33, 5.42, 2.53, sand);
        b.box({0., 2.96, z}, 9.51, .32, 2.76, cut);
        for (double s : {-1., 1.}) {
            Vec3 p{4.64 * s, 0., z};
            b.tube(p - up * 1.2, p + up * 2.92, 1.262, sand, 12, true);
            b.tube(p + up * 2.91, p + up * 3.13, 1.368, cut, 12, true);
        }
    };
    for (int j = -3; j <= 3; j++) {
        double center = pitch * j;
        if (j < 3)
            stonePier(center + pitch * .5);
        for (int i = -2; i <= 2; i++) {
            double x = i * 2.362;
            b.box({x, deck - .61, center}, .265, .62, pitch, cast);
            auto arch = [&](int k) {
                // Circular segment. The lower face is also used by the
                // clearance checks for boats under the two sailing lanes.
                double z = (k - 7.) * 11. / 7.;
                return Vec3{x, 3.21 + std::sqrt(18.06 * 18.06 - z * z) - 14.323, center + z};
            };
            for (int k = 0; k < 14; k++) {
                Vec3 a = arch(k), c = arch(k + 1);
                b.beam(a, c, .286, .33, cast);
                if (k == 0 || k == 13)
                    continue;
                Vec3 t{x, deck - .74, a.z};
                b.tube(a, t, .068, cast, 5);
                if (std::abs(i) == 2 && (k < 5 || k > 9))
                    b.tube(t, c, .052, edge, 4);
            }
        }
        for (int k = -2; k <= 2; k++) {
            b.box({0., deck - .62, center + k * 4.4}, 10.92, .38, .21, edge);
        }
    }
    // The benches on the centreline have two narrow slatted seats, rounded
    // ends and iron scrolls below. Keep the lamps out at the parapets.
    constexpr Paint timber[]{{0x633d31}, {0x895948}, {0x745249}};
    for (double z : {-60.84, -26.5, 15.5, 54.5})
        for (double x : {-.379, .379}) {
            for (double sign : {-1., 1.}) {
                auto p = Vec3{x, deck + .17, z + sign * 2.06};
                b.box(p - up * .109, .401, .043, .157, edge);
                b.box(p - up * .134, .418, .022, .194, cast);
                for (double s : {-1., 1.})
                    b.box(p - up * .075 + east * (s * .15), .047, .052, .061, edge);
                b.box(p + up * .092, .057, .382, .116, cast);
                for (double s : {-1., 1.}) {
                    Vec3 a = p + east * (s * .081);
                    for (int j = 0; j < 10; j++) {
                        auto arc = [&](int i) {
                            double t = i * pi * .196;
                            return a + east * (.074 * std::cos(t)) + up * (.086 * std::sin(t));
                        };
                        b.tube(arc(j), arc(j + 1), .027, cast, 4);
                    }
                }
                auto foot = p + up * .218;
                b.box(foot, .378, .048, .115, edge);
                auto tip = Vec3{x, deck + .46, z + sign * 2.36};
                for (int j = 0; j < 8; j++) {
                    auto roundEnd = [&](int i) {
                        return tip + ring(pi * (i / 8. + (sign > 0. ? 1. : 0.)), .211);
                    };
                    b.triangle(tip, roundEnd(j), roundEnd(j + 1), timber[1]);
                    b.quad(roundEnd(j), roundEnd(j) - up * .048, roundEnd(j + 1) - up * .048, roundEnd(j + 1),
                           timber[0]);
                }
            }
            for (int k = -2; k <= 2; k++)
                for (double sign : {-1., 1.}) {
                    Vec3 p{x + .085 * k, deck + .462, z + sign * 2.056};
                    b.panel(p, south * .0065, east * .0065, soot);
                }
            for (int k = -2; k <= 2; k++)
                b.box({x + .085 * k, deck + .436, z}, .082, .048, 4.726, timber[(k + 3) % 3]);
        }
    for (double s : {-1., 1.}) {
        b.box({s * 5.31, deck - .11, 0.}, .19, .59, 155., edge);
        for (double z : {-55., -33., -11., 11., 33., 55.})
            lantern(b, {s * 5.16, deck + .025, z}, .75);
        for (double y : {.14, 1.09, 1.16})
            b.box({s * 5.21, deck + y, 0.}, .095, .062, 155., cast);
        // Narrow cross braces leave the view across the Seine open.
        for (int j = 0; j <= 72; j++) {
            double z = (j - 36.) * 155. / 72.;
            b.box({s * 5.21, deck + .57, z}, .091, 1.23, .077, cast);
            if (j)
                for (double d : {-1., 1.}) {
                    Vec3 a{s * 5.21, deck + .613 + d * .46, z - 155. / 72.};
                    Vec3 q{s * 5.21, deck + .613 - d * .46, z};
                    b.tube(a, q, .026, edge, 4);
                }
        }
        b.box({0., 2.01, s * 77.}, 11., 10.82, 1.86, sand);
        for (int j = 0; j < 27; j++) {
            double y = deck - .172 * j;
            double z = 77.68 + j * .381;
            b.box({0., (y - 1.54) * .5, s * z}, 10.93, y + 1.54, .382, sand);
            b.box({0., y, s * z}, 11.07, .082, .375, cut);
        }
        for (double side : {-1., 1.}) {
            b.beam({side * 5.19, deck + 1.16, s * 77.5}, {side * 5.19, 4.26, s * 87.85}, .098, .084, cast);
            for (int j = 0; j < 7; j++)
                b.box({side * 5.19, deck + .61 - .688 * j, (77.68 + j * 1.524) * s}, .083, 1.28, .093, cast);
        }
    }
}

// A masonry drum, a roof made of annular courses, and projecting radial
// ribs. Varying rise and radius keeps the low Institut cupola distinct
// from the taller gilded cap at Les Invalides.
void dome(Builder& b, Vec3 base, double r, double rise, int ribs, Paint sheet, Paint ribPaint, bool eyes) {
    constexpr int bands = 9;
    int divisions = ribs * 4;
    auto at = [&](int i, int j) {
        double a = i * pi * 2. / divisions, theta = 1.423 * j / bands;
        return base + ring(a, r * std::cos(theta)) + up * (rise * std::sin(theta));
    };
    for (int i = 0; i < divisions; i++) {
        for (int j = 0; j < bands; j++) {
            auto a = at(i, j), c = at(i + 1, j), e = at(i, j + 1);
            b.quad(a, c, at(i + 1, j + 1), e, sheet);
            if (i % 4 == 0)
                b.beam(a, e, .038 * r, .042 * r, ribPaint);
        }
        b.triangle(at(i, bands), at(i + 1, bands), base + up * rise, sheet);
        if (eyes && i % 4 == 2) {
            Vec3 n = ring(i * pi * 2. / divisions);
            Vec3 a = base + n * (r * .789) + up * (rise * .63);
            Vec3 p = a + up * (r * .098) + n * (r * .089);
            b.tube(a - n * (r * .16), p, r * .074, ribPaint, 8, true);
            b.tube(p, p + n * .05, r * .044, soot, 8, true);
        }
    }
}

void drum(Builder& b, Vec3 base, double r, double height, int bays, Paint face, Paint trim) {
    b.tube(base, base + up * height, r, face, bays * 4, true);
    for (double y : {.0, .07, .91, .99})
        b.tube(base + up * (height * y), base + up * (height * (y + .039)), r * 1.054, trim, bays * 4, true);
    for (int i = 0; i < bays; i++) {
        double theta = 2. * pi * i / bays;
        Vec3 n = ring(theta), line = ring(theta + pi / bays);
        Front f{b, base + n * r, n};
        double width = r * 2.52 / bays;
        sash(f.move(0., height * .165), width, height * .48, pane);
        archHead(f.move(0., height * .65), width * .53, pane);
        b.tube(base + line * r + up * (height * .096), base + line * r + up * (height * .91), r * .047, trim,
               8);
        b.tube(base + line * r + up * (height * .856), base + line * r + up * (height * .931), r * .076, cut,
               8, true);
    }
}

void steeple(Builder& b, Vec3 foot, double scale, Paint paint, Paint trim = brass) {
    auto y = [&](double h) { return foot + up * (h * scale); };
    b.tube(y(-.78), y(.56), 2.26 * scale, paint, 16, true);
    for (int j = 0; j < 8; j++) {
        Vec3 p = ring(pi * j / 4., 1.54 * scale);
        b.tube(y(.45) + p, y(3.24) + p, .189 * scale, paint, 6);
        b.tube(y(.45) + p, y(1.25) + p, .276 * scale, trim, 6, true);
    }
    b.tube(y(3.19), y(3.65), 2.04 * scale, trim, 16, true);
    dome(b, y(3.66), 1.89 * scale, 1.36 * scale, 8, paint, trim, false);
    b.tube(y(4.92), y(5.36), .49 * scale, trim, 8, true);
    b.tube(y(5.36), y(7.81), .059 * scale, bronze, 6, true);
    b.tube(y(6.86) - east * (.61 * scale), y(6.86) + east * (.61 * scale), .063 * scale, bronze, 6, true);
}

void institut(Builder& b) {
    b.box({0., 5.22, .97}, 28.2, 18.49, 20.5, parisStone);
    cornice(b, {0., 14.49, 1.}, 28.2, 20.51);
    drum(b, up * 13.95, 9.63, 11.34, 10, parisStone, cut);
    dome(b, up * 25.67, 9.86, 10.23, 10, slate, pewter, true);
    steeple(b, up * 35.85, 1.06, slate);
    Front church{b, {0., 0., -9.28}, north};
    for (int i = 0; i < 8; i++) {
        double d = 7.03 - i * .32;
        church.rib(0., -.23 + i * .17, d * .5, 21.85 - i * .35, .44, d, cut);
    }
    church.face(0., 4.65, .04, 4.16, 7.61, soot);
    for (double sign : {-1., 1.}) {
        for (double x : {3.36, 6.01, 8.52}) {
            column(b, church.at(sign * x, 1.14, 3.46), 11.13, .83);
        }
        for (double x : {6.6, 9.08})
            church.ledge(sign * x, 6.77, 0., 1.31, 11.42, .41, honey);
    }
    church.rib(0., 13.18, 1.84, 20.67, 2.23, 5.42, parisStone);
    church.ledge(0., 12.39, 4.49, 20.98, .32, .47, cut);
    pediment(church.move(0., 14.71, 4.52), 21.4, 4.36, .87, Relief::ornaments);
    b.tube(church.at(0., 16.22, 4.56), church.at(0., 16.22, 4.89), 1.28, bronze, 20, true);
    for (int j = 0; j < 12; j++) {
        double theta = j * pi / 6.;
        church.face(.96 * std::cos(theta), 16.22 + .96 * std::sin(theta), 4.91, .12, .13, brass);
    }
    // Half-moon front. The controls follow the inflections of the river
    // side of the original Quatre-Nations footprint in the starter tile.
    constexpr Vec3 outline[]{{12.5, 0., -6.19},   {18., 0., -7.8},   {23., 0., -10.},   {28., 0., -13.18},
                             {32.68, 0., -17.93}, {36., 0., -23.42}, {46.8, 0., -23.42}};
    for (double s : {-1., 1.}) {
        for (int i = 0; i < 6; i++) {
            auto reflect = [&](Vec3 v) { return Vec3{v.x * s, 0., v.z}; };
            Vec3 a = reflect(outline[i]), c = reflect(outline[i + 1]), n = unit(cross(up, c - a)) * s;
            Vec3 p = (a + c) * .5;
            Front f{b, p, n};
            double w = length(a - c);
            f.rib(0., 5.14, -6.03, w + .48, 17.39, 12.06, parisStone);
            f.rib(0., 13.97, -6.03, w + .91, .39, 12.94, cut);
            f.rib(0., 8.34, -5.93, w + .63, .25, 12.61, cut);
            f.rib(0., 14.23, -6.03, w + .77, .28, 12.32, pewter);
            double step = std::min(4.58, w * .61);
            for (double x : {-.5, .5})
                sash(f.move(x * step, 9.18), 1.44, 3.88, casement);
            sash(f.move(0., -.71), 2.59, 5.83, soot);
            archHead(f.move(0., 5.16), 1.43, pane);
            f.ledge(0., 6.98, .0, 3.7, .39, .37, cut);
            column(b, f.at(-w * .45, -.71, .3), 8.92, .29);
        }
        Vec3 end{s * 54.86, -1.86, -29.03};
        b.box(end + up * 6.68, 20.56, 19.42, 21.24, parisStone);
        cornice(b, end + up * 16.43, 20.56, 21.24);
        mansard(b, end + up * 16.71, 20.38, 21.14, 6.78, slate);
        for (Vec3 n : {north, east * s, east * (-s), south}) {
            Front f{b, end + n * (n.x == 0. ? 10.62 : 10.28), n};
            for (int i = -1; i <= 1; i++) {
                double x = i * 6.11;
                sash(f.move(x, 1.04), 2.16, 5.3, pane);
                archHead(f.move(x, 6.39), 1.19, pane);
                sash(f.move(x, 9.54), 2.14, 4.68, warm);
                pediment(f.move(x, 14.64, .12), 3.23, .68, .39);
            }
            f.ledge(0., 8.1, .0, 20.93, .53, .41, cut);
            dormers(f.move(0., 16.77, -.22), 16., 3);
        }
        for (double t : {-1., 1.})
            chimney(b, end + Vec3{6.24 * s, 17.15, t * 6.29}, 6.45, 1.09);
    }
    // Complete the links behind the arcaded wings, leaving two courts open.
    for (double sign : {-1., 1.}) {
        b.box({sign * 24., 6.21, 11.01}, 20., 17.33, 6.14, honey);
        b.box({sign * 24., 14.91, 11.01}, 20., .35, 6.23, pewter);
        auto a = Vec3{33.28 * sign, 6.02, 11.17}, c = Vec3{42.71 * sign, 6.02, -18.86};
        b.beam(a, c, 10.71, 17.27, parisStone);
        b.beam(a + up * 8.75, c + up * 8.75, 10.93, .62, pewter);
    }
}

void mazarine(Builder& b) {
    // The eastern wing runs obliquely down Rue Mazarine. Keep the long
    // court and the two rooflines split rather than filling its envelope.
    for (double s : {-1., 1.}) {
        auto p = Vec3{17.4 * s, .0, .0};
        gallery(b, p, 118., 8.26, 21, east * s, Order::inner, Order::inner, true, false);
        gallery(b, {.0, 0., 55.3 * s}, 27., 7.94, 6, south * s, Order::inner, Order::inner, true);
        for (double z : {-1., 1.})
            elevation({b, p + south * (z * 59.), south * z}, 8.23, 2, Order::inner);
    }
}

// Hardouin-Mansart's gilded dome and lantern. The ribs have a wide
// gilt apron over dark lead and separate raised sculptural decoration.
void royalDome(Builder& b) {
    constexpr Paint leaf{0xd9af6b, steel}, highlight{0xf4d48a, steel}, lead{0x717678, steel};
    auto ringCourse = [&](double y, double r, double h, Paint m) {
        b.tube(up * y, up * (y + h), r, m, 48, true);
    };
    ringCourse(29.7, 15.29, 18.59, parisStone);
    ringCourse(33.83, 15.83, .41, honey);
    ringCourse(34.24, 15.53, .53, cut);
    ringCourse(46.27, 16.03, 1.03, parisStone);
    ringCourse(47.32, 16.28, .42, carved);
    ringCourse(47.74, 16.57, .51, cut);
    ringCourse(48.14, 14.46, 11.18, parisStone);
    ringCourse(49.59, 15.23, .26, honey);
    ringCourse(49.85, 15.34, .37, cut);
    ringCourse(57.93, 14.92, .61, honey);
    ringCourse(58.54, 15.11, .68, cut);
    ringCourse(59.22, 14.62, .48, carved);
    ringCourse(59.69, 14.31, 1.07, leaf);
    for (int i = 0; i < 12; i++) {
        double a = (i + .5) * pi / 6.;
        Vec3 n = ring(a), next = ring(a + pi / 12.);
        Front lower{b, n * 15.29, n};
        sash(lower.move(0., 35.21), 3.05, 8.16, pane);
        pediment(lower.move(0., 43.87), 4.12, .512, .28);
        for (double s : {-1., 1.}) {
            auto side = cross(up, next) * (.947 * s);
            auto offset = next * (i % 2 ? 16.18 : 15.39);
            column(b, side + offset + up * 33.61, 12.53, .647);
            if (i % 2) {
                auto p = side + next * 16.64;
                b.box(p + up * 47.18, 3.26, 2.19, 3.26, parisStone);
                b.box(p + up * 48.26, 3.56, .45, 3.56, cut);
            }
        }
        Front upper{b, n * 14.46, n};
        sash(upper.move(0., 50.33), 2.64, 4.48, pane);
        archHead(upper.move(0., 54.86), 1.4, pane);
        Front pilaster{b, next * 14.46, next};
        pilaster.ledge(0., 53.99, -.076, 1.19, 8.51, .44, parisStone);
        pilaster.ledge(0., 57.59, .21, 1.71, .683, .58, cut);
        finial(b, next * 14.79 + up * 58.94, 2.84, i, bronze);
        // The visor and gold diamonds on every other bay sit against
        // the external buttresses of the upper drum.
        if (i % 2) {
            Front visor{b, next * 17.45, next};
            visor.rib(0., 49.07, -.58, 4.64, 1.69, 2.04, parisStone);
            visor.ledge(0., 49.94, -.11, 4.77, .49, .91, cut);
            finial(b, visor.at(0., 50.13, -.58), 4.22, i, bronze);
        }
    }
    constexpr double spring = 60.57, radius = 14.19, rise = 15.34;
    dome(b, up * spring, radius, rise, 12, lead, highlight, false);
    for (int i = 0; i < 12; i++) {
        double a = i * pi / 6.;
        Vec3 n = ring(a), tangent = cross(up, n);
        auto surface = [&](int j) {
            double t = j * 1.423 / 9.;
            return up * (spring + rise * std::sin(t)) + n * (radius * std::cos(t) + .053);
        };
        for (int j = 0; j < 8; j++) {
            Vec3 p = surface(j), q = surface(j + 1);
            for (double sign : {-1., 1.}) {
                Vec3 t = tangent * sign;
                Vec3 u = p + t * (1.02 - j * .079), v = q + t * (.94 - j * .079);
                if (sign > 0.)
                    b.quad(p, u, v, q, leaf);
                else
                    b.quad(u, p, q, v, leaf);
                b.tube(u, v, .076, highlight, 5);
            }
        }
        // Repeating trophies follow the meridian. Small dark openings
        // and rings make the negative space in the gold visible in flight.
        Vec3 m = ring(a + pi / 12.), u = cross(up, m);
        auto medallion = [&](double t) {
            return up * (spring + rise * std::sin(t)) + m * (radius * std::cos(t) + .26);
        };
        Vec3 p = medallion(.548);
        for (int j = 0; j <= 3; j++) {
            double theta = .18 + j * .205;
            auto start = medallion(theta - .133);
            auto d = medallion(theta + .116);
            b.tube(start, d, .227, leaf, 6);
            b.tube(start + u * .54, d + u * .54, .064, leaf, 4);
            b.tube(start - u * .54, d - u * .54, .064, leaf, 4);
        }
        Vec3 out = unit(m + up * .58);
        b.tube(p - out * .28, p + out * .13, .78, leaf, 10, true);
        b.tube(p + out * .117, p + out * .24, .46, soot, 10, true);
        for (double sign : {-1., 1.}) {
            for (int k = 0; k < 3; k++) {
                auto stem = medallion(.12 + .13 * k);
                auto bud = medallion(.231 + .13 * k) + u * (sign * (.89 + .16 * (k % 2)));
                b.tube(stem, bud, .265, leaf, 5, true);
                b.tube(bud, medallion(.316 + .13 * k) + u * (sign * .26), .211, highlight, 5);
                b.tube(bud - u * (sign * .213), bud + u * (sign * .183), .294, leaf, 6, true);
            }
            b.tube(medallion(.61), medallion(.965) + u * (sign * .479), .187, leaf, 5);
        }
    }
    // Two-stage pierced lantern above the dome, then the long spire.
    ringCourse(74.39, 4.58, .73, leaf);
    ringCourse(75.12, 3.93, 2.38, lead);
    ringCourse(77.46, 4.61, .78, leaf);
    ringCourse(78.24, 4.37, .37, highlight);
    ringCourse(78.61, 3.83, .85, leaf);
    ringCourse(85.61, 3.44, .34, highlight);
    dome(b, up * 85.9, 3.27, 2.36, 6, leaf, highlight, false);
    for (int i = 0; i < 18; i++) {
        Vec3 n = ring(i * pi / 9.);
        b.tube(n * 4.08 + up * 75.4, n * 4.08 + up * 77.51, .225, leaf, 6);
        if (i % 3)
            continue;
        for (double sign : {-1., 1.}) {
            auto p = n * 3.02 + cross(up, n) * (sign * .365);
            b.tube(p + up * 79.21, p + up * 85.37, .326, leaf, 8);
            b.tube(p + up * 84.87, p + up * 85.79, .489, highlight, 8, true);
            b.tube(p + up * 79.01, p + up * 79.96, .456, highlight, 8, true);
        }
        finial(b, n * 3.17 + up * 85.68, 2.51, i, leaf);
    }
    ringCourse(88.09, 1.37, 1.13, leaf);
    b.taper(up * 89.14, up * 101.83, 1.56, 1.56, .28, .28, leaf);
    for (int i = 0; i < 4; i++)
        b.tube(up * 89.17 + ring(i * .5 * pi, .785), up * 101.93, .113, highlight, 5);
    ringCourse(101.38, .568, .82, highlight);
    b.tube(up * 102.11, up * 107., .087, leaf, 8, true);
    b.tube(up * 105.18 - east * 1.18, up * 105.18 + east * 1.18, .087, highlight, 8, true);
}

// Long slate-roofed ranges bounding the small courts of the hospital.
// The south wings are lower and asymmetric on the two sides of the Dome.
void hospitalRange(Builder& b, Vec3 p, double length, double width, bool alongX, bool tall = false) {
    double w = alongX ? length : width, d = alongX ? width : length, h = tall ? 15.26 : 12.47;
    Vec3 n = alongX ? south : east;
    b.box(p + up * (h * .5 - 3.01), w, h + 6.02, d, parisStone);
    cornice(b, p + up * h, w, d);
    auto peak = p + up * (h + (tall ? 7.57 : 4.36));
    b.taper(p + up * (h + .19), peak, w, d, alongX ? w - 7. : .38, alongX ? .38 : d - 7., slate);
    int count = std::max(1, int(length / (tall ? 4.64 : 5.31)));
    for (double s : {-1., 1.}) {
        Front outside{b, p + n * (s * width * .5), n * s};
        for (int i = 0; i < count; i++) {
            double x = ((i + .5) / count - .5) * length;
            for (double y : {3.61, 8.71}) {
                outside.face(x, y, .056, 1.87, 3.17, carved);
                outside.face(x, y, .101, 1.49, 2.92, (i + int(y)) % 11 ? casement : warm);
                outside.face(x, y, .14, .091, 2.91, buff);
            }
            if (tall)
                outside.face(x, 12.78, .051, 1.59, 1.81, casement);
        }
        if (tall)
            dormers(outside.move(0., h + .36, -.16), length * .93, count);
        outside.ledge(0., 6.02, .0, length, .24, .38, cut);
    }
    for (double s : {-1., 1.}) {
        Front end{b, p + cross(up, n) * (s * length * .5), cross(up, n) * s};
        for (double y : {3.63, 8.64}) {
            for (double x : {-1.97, 1.97})
                sash(end.move(x, y), 1.33, 2.95, pane);
        }
    }
    int funnels = std::max(1, int(length / 16.));
    for (int i = 0; i < funnels; i++) {
        auto v =
            p + cross(up, n) * (((i + .5) / funnels - .5) * length) + n * (width * .286) + up * (h + 2.06);
        chimney(b, v, tall ? 5.87 : 3.13, 1.56);
    }
}

void southernRanges(Builder& b) {
    // Short galleries against the rear of the main courtyard.
    for (double s : {-1., 1.}) {
        hospitalRange(b, {s * 38.56, -.45, -71.14}, 58.74, 13.09, false, true);
        hospitalRange(b, {s * 44.86, -.53, -9.77}, 66.7, 10.39, false);
    }
    hospitalRange(b, {-94.1, -.67, 17.88}, 88.31, 11.32, true);
    hospitalRange(b, {-132.97, -.63, -42.08}, 108.68, 10.84, false);
    hospitalRange(b, {-93.49, -.64, -40.69}, 105.96, 10.68, false);
    hospitalRange(b, {-87.91, -.72, -37.34}, 79.24, 11.06, true);
    hospitalRange(b, {-115.31, -.73, -97.58}, 28.74, 9.68, true);
    hospitalRange(b, {91.84, -.51, 18.12}, 83.86, 9.48, true);
    hospitalRange(b, {129.65, -.74, -44.28}, 115.78, 9.14, false);
    hospitalRange(b, {89.62, -.64, -40.21}, 108.9, 9.68, false);
    hospitalRange(b, {87.41, -.75, -18.32}, 75.93, 9.28, true);
    hospitalRange(b, {87.71, -.66, -55.1}, 75.33, 10.16, true);
    hospitalRange(b, {114.23, -.64, -98.21}, 29.09, 9.61, true);
}

// Formal parterres. Broad clipped yew cones beside the forecourt and
// the two low semicircular ends of the lawns facing Place Vauban.
void yew(Builder& b, Vec3 p, double height) {
    constexpr Paint leaves[]{{0x354325}, {0x445330}, {0x3b5028}, {0x3a4826}};
    auto crown = [&](int i, int j) {
        double h = j * .242 - .276;
        double r = height * .417 * std::sqrt(1. - h) * (1. - h * .34);
        return p + ring(i * pi / 5., r) + up * (h * height);
    };
    for (int i = 0; i < 10; i++) {
        for (int j = 0; j < 5; j++) {
            b.quad(crown(i, j), crown(i + 1, j), crown(i + 1, j + 1), crown(i, j + 1),
                   leaves[(i * 11 + j) % 4]);
        }
        b.triangle(crown(i, 5), crown(i + 1, 5), p + up * height, leaves[(i + 3) % 4]);
    }
}

void formalGardens(Builder& b) {
    for (double s : {-1., 1.}) {
        auto bed = [&](double x, double z) { return Vec3{s * 18.84 + x, -.155 - z * .0114 + s * .135, z}; };
        Vec3 start = bed(0., 54.1);
        for (int j = 0; j < 14; j++) {
            auto p = [&](int i) {
                double t = i * pi / 14.;
                return bed(-8.91 * std::cos(t), 54.1 - 8.91 * std::sin(t));
            };
            auto a = p(j), q = p(j + 1);
            b.triangle(start, q, a, {0x626934});
            hedgerow(b, a, q, .285, .47);
        }
        b.quad(bed(-8.91, 54.1), bed(-8.91, 82.3), bed(8.91, 82.3), bed(8.91, 54.1), {0x5b672f});
        for (double x : {-8.91, 8.91})
            hedgerow(b, bed(x, 54.1), bed(x, 82.3), .293, .44);
        hedgerow(b, bed(-8.91, 82.3), bed(8.91, 82.3), .284, .49);
        yew(b, bed(.46, 40.5), 3.25);
    }
}

void invalides(Builder& b) {
    southernRanges(b);
    formalGardens(b);
    // Square church, four shallow frontages and raised crossing over
    // the roofs. The outer projections are independent of the portico.
    b.box({0., 12.04, 0.}, 50.31, 33.31, 50.31, parisStone);
    for (double y : {2.21, 14.63, 27.64, 28.69})
        cornice(b, up * y, 50.31, 50.31);
    b.box(up * 29.34, 42.04, 2.61, 42.04, pewter);
    b.box(up * 30.62, 33.11, 2.36, 33.11, honey);
    cornice(b, up * 31.74, 33.11, 33.11);
    for (auto n : {south, east, west, north}) {
        Front base{b, n * 25.155, n};
        for (double sign : {-1., 1.}) {
            double x = 17.48 * sign;
            for (double y : {4.21, 17.72}) {
                sash(base.move(x, y), 3.54, 6.18, pane);
                base.ledge(x, y + 6.53, .07, 4.67, .49, .64, cut);
                base.ledge(x, y - .22, .07, 4.98, .61, .42, honey);
                for (double s : {-1., 1.}) {
                    base.ledge(x + s * 3.61, y + 3.25, -.04, 1.11, 10.67, .58, parisStone);
                    base.ledge(x + s * 3.61, y + 8.14, .46, 1.54, .79, .42, cut);
                }
            }
        }
        if (n.z != 0.)
            continue;
        base.rib(0., 12.94, 1.19, 16.42, 32.49, 2.44, parisStone);
        for (double y : {3.1, 16.38}) {
            Front f = base.move(0., y, 2.41);
            sash(f, 3.57, 7.63, pane);
            archHead(f.move(0., 7.66), 1.86, pane);
            for (double s : {-1., 1.})
                for (double d : {4.07, 6.27})
                    column(b, f.at(s * d, -.65, .53), 11.1, .639);
            f.ledge(0., 10.77, .0, 17.52, .49, 1.47, cut);
        }
        pediment(base.move(0., 28.31, 2.88), 17.57, 3.89, 1.02, Relief::ornaments);
    }
    // The gilded doorway and the two orders face the Place Vauban.
    Front f{b, south * 28.22, south};
    f.rib(0., 12.13, -1.56, 26.64, 32.54, 3.18, parisStone);
    for (int i = 0; i < 15; i++) {
        double y = 1.92 - i * .17;
        b.box({0., y - .64, 31.99 + i * .33}, 27.1 + .31 * i, 1.28, .35, cut);
    }
    f.rib(0., 1.02, 1.84, 27.2, 1.94, 3.78, cut);
    for (double sign : {-1., 1.}) {
        f.ledge(sign * 1.1, 5.23, .07, 2.18, 6.47, .23, shadow);
        for (double y : {3.25, 5.32, 7.32}) {
            double x = sign * 1.11;
            f.ledge(x, y, .31, 1.68, 1.65, .08, bronze);
            auto p = f.at(x, y, .38);
            b.tube(p, p + south * .16, .51, brass, 8, true);
            b.tube(p + south * .14, p + south * .23, .342, shadow, 8, true);
        }
        f.ledge(sign * 1.12, 8.85, .08, 2.26, .56, .46, cut);
    }
    f.ledge(0., 10.17, .03, 5.38, 2.11, .24, honey);
    sash(f.move(0., 16.49, .04), 4.61, 7.12, pane);
    archHead(f.move(0., 23.68, .04), 2.4, honey);
    f.ledge(0., 16.23, .08, 5.71, .57, .84, cut);
    for (double y : {2.33, 15.79}) {
        for (double s : {-1., 1.}) {
            for (double x : {3.63, 5.92, 12.24}) {
                column(b, f.at(s * x, y - .27, x < 7. ? 2.89 : 1.13), 11.47, .744);
            }
            f.ledge(s * 9.21, y + 4.39, .04, 2.67, 6.73, .21, honey);
            f.ledge(s * 9.21, y + 1.16, .25, 3.02, .29, .56, cut);
            archHead(f.move(s * 9.21, y + 7.72, .21), 1.33, honey);
            finial(b, f.at(s * 9.21, y + 1.34, 1.07), 5.47, y < 3. ? 1 : 2, parisStone);
        }
        f.ledge(0., y + 11.61, .07, 26.88, 1.03, 1.96, parisStone);
        f.ledge(0., y + 11.62, 1.99, 14.17, 1.12, 1.93, parisStone);
        f.ledge(0., y + 12.29, .07, 27.47, .52, 2.29, cut);
        f.ledge(0., y + 12.29, 2.32, 15.04, .54, 1.82, cut);
    }
    pediment(f.move(0., 28.47, 3.78), 15.24, 3.98, .913, Relief::figures);
    // West and east aisles, nave and the rear attachment to Saint Louis.
    b.tube({0., -5., -28.06}, {0., 30.51, -28.06}, 10.35, parisStone, 28, true);
    b.box({0., 8.59, -69.64}, 15.69, 28.48, 68.42, parisStone);
    cornice(b, {0., 22.87, -69.64}, 15.69, 68.42);
    b.taper({0., 23.11, -69.64}, {0., 35.41, -69.64}, 16.14, 68.42, .31, 67.18, slate);
    // The bell niche above the rear gable is visible above the cloister.
    Front niche{b, {0., 23.12, -103.77}, north};
    pediment(niche, 15.82, 6.48, .47);
    niche.ledge(0., 5.25, .61, 4.2, 10.55, 1.32, slate);
    niche.face(0., 4.83, 2., 2.71, 5.62, soot);
    archHead(niche.move(0., 7.66, 2.), 1.36, soot);
    niche.ledge(0., 1.97, 1.64, 3.51, .45, 1., buff);
    finial(b, niche.at(0., 2.19, 2.54), 4.58, 2, bronze);
    dome(b, niche.at(0., 10.53, .96), 2.16, 2.82, 6, slate, seam, false);
    b.tube(niche.at(0., 13.34, 1.06), niche.at(0., 15.82, 1.06), .103, brass, 8);
    for (double s : {-1., 1.}) {
        b.box({s * 10.77, 5.63, -69.63}, 6.51, 18.66, 68.18, parisStone);
        b.taper({s * 10.77, 14.97, -69.63}, {s * 8.16, 17.21, -69.63}, 6.89, 68.31, .82, 66.48, slate);
        Front side{b, {s * 7.845, 0., -69.64}, east * s};
        for (int i = -5; i <= 5; i++) {
            auto window = side.move(i * 5.73, 17.19);
            sash(window, 2.45, 3.59, pane);
            archHead(window.move(0., 3.64), 1.28, pane);
            sash(window.move(0., -14., 6.18), 2.19, 6.33, pane);
            window.ledge(2.91, 1.96, .04, .94, 6.98, .79, cut);
        }
    }
    royalDome(b);
}

// Two open, superimposed walks in the Cour d'honneur. Lift the second
// level off the sloping court and give every arch a stone soffit.
void cloister(Front f, double span, int bays, double depth, bool entrance) {
    double pitch = span / bays, gap = pitch * .645;
    for (double y : {6.84, 14.58}) {
        f.rib(0., y, -2.16, span, .72, 4.4, parisStone);
        f.ledge(0., y + .32, .04, span, .27, .57, cut);
    }
    for (int i = 0; i < bays; i++) {
        double x = (i + .5) * pitch - span * .5;
        bool pass = entrance && std::abs(x) < pitch * 1.4;
        Front bay = f.move(x, 0.);
        if (!pass) {
            bay.rib(0., 4.46, -.5 * (4.28 + depth), pitch, 20.88, depth - 4.28, parisStone);
            bay.face(0., 2.72, -4.23, 2.71, 5.36, shadow);
            bay.face(0., 10.52, -4.23, 1.91, 3.29, casement);
        } else {
            bay.rib(0., 10.96, -.5 * (4.28 + depth), pitch, 8.16, depth - 4.28, parisStone);
        }
        for (double y : {3.43, 11.63}) {
            double top = y < 6. ? 6.63 : 14.39;
            double start = y < 6. ? -4.77 : 7.17;
            double d = pass && y < 6. ? depth : 1.39;
            vault(bay, gap, y, top, d, 6);
            for (double s : {-1., 1.}) {
                double u = s * (pitch + gap) * .25;
                bay.rib(u, (top + start) * .5, -d * .5, (pitch - gap) * .5, top - start, d, parisStone);
            }
            if (i)
                bay.ledge(-.5 * pitch, y, .01, pitch - gap + .28, .192, .214, cut);
        }
        bay.rib(0., 7.51, -.31, gap, .77, .58, parisStone);
        bay.ledge(0., 7.94, .01, gap + .31, .18, .16, cut);
        for (int k = -3; k <= 3; k++)
            bay.face(k * gap * .126, 7.59, .034, .176, .501, carved);
    }
}

void tricolour(Builder& b, Vec3 pole) {
    b.tube(pole, pole + up * 11.12, .081, bronze, 8, true);
    for (int j = 0; j < 6; j++) {
        constexpr Paint dye[]{{0x27395d}, {0xf0eadc}, {0xaf342e}};
        auto p = [&](int i) { return pole + Vec3{-.891 * i, 10.71 - .137 * i, .418 * std::sin(i * 1.56)}; };
        Vec3 a = p(j), c = p(j + 1), d = up * 2.97;
        b.quad(a, c, c - d, a - d, dye[j / 2]);
        b.quad(c, a, a - d, c - d, dye[j / 2]);
    }
}

void invalidesGate(Builder& b) {
    // Northern triumphal entrance. The central passage continues through
    // the three bays of the cloister. Rib the hood to catch sunset light.
    Front f{b, {0., 0., -70.92}, north};
    constexpr double pitch = 64. / 13.;
    for (int k = -1; k <= 1; k++) {
        auto gate = f.move(k * pitch, 0.);
        double gap = pitch * .645;
        vault(gate, gap, 3.43, 6.54, 6.93, 8);
        for (double s : {-1., 1.})
            gate.rib(s * (pitch + gap) * .25, .93, -3.47, .5 * (pitch - gap), 11.22, 6.94, parisStone);
        sash(gate.move(0., 7.17, .22), 1.8, 5.16, pane);
        gate.ledge(0., 12.83, .31, 2.34, .39, .44, cut);
        if (k) {
            b.tube(gate.at(0., 5.78, .04), gate.at(0., 5.78, .29), .731, carved, 10, true);
            b.tube(gate.at(0., 5.78, .27), gate.at(0., 5.78, .46), .536, soot, 10, true);
        }
    }
    f.rib(0., 11.01, -3.34, 18.86, 9.01, 6.79, parisStone);
    f.ledge(0., 6.65, .08, 14.49, .36, .55, honey);
    f.ledge(0., 14.51, .06, 15.13, .42, .78, cut);
    for (double s : {-1., 1.}) {
        f.rib(8.55 * s, .35, -3.35, 2.38, 12.71, 6.81, parisStone);
        for (double x : {7.95, 9.21})
            column(b, f.at(x * s, -4.66, .91), 18.98, .524);
        f.ledge(s * 8.62, 14.91, .29, 3.67, 1.52, 1.84, cut);
        f.ledge(s * 8.62, 15.57, .38, 4.17, .41, 1.89, parisStone);
        f.rib(7.27 * s, -2.55, 1.94, 2.96, 3.61, 3.52, honey);
        f.ledge(7.27 * s, -.69, 1.36, 3.17, .32, 2.44, cut);
        finial(b, f.at(7.27 * s, -.54, 2.37), 4.66, int(s + 1.), parisStone);
    }
    auto arch = f.move(0., 14.19, .38);
    archHead(arch, 8.44, honey);
    for (int i = 0; i < 24; i++) {
        auto point = [&](int j) {
            double a = j * pi / 24.;
            return arch.at(-9.84 * std::cos(a), 9.84 * std::sin(a), 1.11);
        };
        auto a = point(i), c = point(i + 1);
        b.quad(a, c, c + south * 7.86, a + south * 7.86, slate);
        b.beam(a, c, .86, .69, cut);
        b.tube(a, f.foot + (a - f.foot) * .986, .285, buff, 6, true);
    }
    f.ledge(0., 15.54, .51, 9.79, 1.41, .36, parisStone);
    for (int k = -3; k <= 3; k++) {
        double x = k * 1.11;
        finial(b, f.at(x, 16.16, .94), k ? 1.86 : 4.11, k + 3, buff);
    }
    tricolour(b, {0., 23.6, -67.14});
}

void hotelDesInvalides(Builder& b) {
    constexpr double width = 64., length = 102., depth = 13.04;
    for (double s : {-1., 1.}) {
        cloister({b, {s * 32., 0., 0.}, west * s}, length, 21, depth, false);
        cloister({b, {0., 0., s * 51.}, north * s}, width, 13, depth, s < 0.);
        b.taper({s * 38.52, 14.96, 0.}, {s * 38.52, 22.17, 0.}, depth + .46, length + .43, .39, length - .49,
                slate);
        dormers({b, {s * 32.09, 15.02, 0.}, west * s}, length * .993, 21);
        Front crossWing{b, {s * 32., 0., 0.}, west * s};
        crossWing.ledge(0., 14.88, .02, 14.71, .36, .57, cut);
        pediment(crossWing.move(0., 15.21, .06), 14.83, 3.64, .72, Relief::ornaments);
        // Corner courts around the central oblong. A gallery across each
        // of the two side courts connects the main block to the outer one.
        hospitalRange(b, {s * 90., -.12, 0.}, length, 13.11, false, true);
        hospitalRange(b, {s * 64.2, .046, 0.}, 38.28, 12.73, true, true);
        // Two strips behind the ends of the short cloisters. Their
        // pitched roofs run continuously along the north and south faces.
        for (double side : {-1., 1.}) {
            b.box({s * 64.64, 4.84, side * 57.52}, 65.28, 20.21, depth, parisStone);
            b.box({s * 92.18, 4.79, side * 60.42}, 17.33, 20.48, 18.51, parisStone);
            cornice(b, {s * 92.18, 15.52, side * 60.42}, 17.33, 18.51);
            b.taper({s * 92.18, 15.71, side * 60.42}, {s * 92.18, 23.36, side * 60.42}, 17.41, 18.56, 1.13,
                    4.97, slate);
            for (double y : {2.91, 8.84, 12.94}) {
                Front wall{b, {s * 64.21, 0., side * 51.}, north * side};
                Front outer{b, {s * 45.04, 0., side * 28.}, east * s};
                for (int i = -3; i <= 3; i++) {
                    wall.face(i * 5.19, y, .09, 1.51, 2.79, casement);
                    outer.face(i * 5.81, y, .09, 1.51, 2.79, casement);
                }
            }
        }
        b.taper({0., 14.94, s * 57.52}, {0., 22.59, s * 57.52}, 183.15, 13.52, 181.91, .71, slate);
        for (int k = -8; k <= 8; k++)
            if (k != 0)
                chimney(b, {k * 10.41, 17.42, s * 59.64}, 6.22, 1.81);
        for (double x : {-20.14, 20.14})
            dormers({b, {x, 15.21, s * 51.21}, north * s}, 24.1, 5);
        Front end{b, {0., 0., s * 51.}, north * s};
        for (double x : {-7.31, -2.43, 2.43, 7.31})
            column(b, end.at(x, -3.71, .69), 10.32, .395);
        for (double x : {-7.31, 7.31}) {
            end.ledge(x, 10.96, .04, 1.23, 7.62, .57, parisStone);
            end.ledge(x, 14.27, .47, 1.61, .43, .44, cut);
        }
        end.ledge(0., 14.91, .05, 15.96, .38, .73, cut);
        pediment(end.move(0., 15.21, .36), 16.02, 3.92, .68, Relief::ornaments);
        b.tube(end.at(0., 16.69, .51), end.at(0., 16.69, .84), .896, cut, 12, true);
        b.tube(end.at(0., 16.69, .78), end.at(0., 16.69, .91), .654, soot, 12, true);
        // Principal facades have four ranks of windows and a low attic.
        Front outside{b, {0., 0., s * 64.04}, south * s};
        for (double y : {2.4, 11.87, 14.69})
            outside.ledge(0., y, .02, 183., .339, .49, cut);
        for (int k = -18; k <= 18; k++) {
            if (std::abs(k) < 3)
                continue;
            double x = k * 4.47;
            for (double y : {-.67, 3.66, 8.24, 12.49}) {
                if (s > 0. && y < 1.)
                    continue;
                sash(outside.move(x, y), 1.55, y > 12. ? 1.72 : 2.73, casement);
            }
            archHead(outside.move(x, 2.06, .034), .82, pane);
        }
        for (double side : {-1., 1.}) {
            dormers(outside.move(47.17 * side, 15.14, -.22), 73.57, 16);
            Front corner = outside.move(92.21 * side, 0., 5.635);
            for (double y : {.47, 4.36, 8.76, 12.46}) {
                for (int i = -1; i <= 1; i++)
                    sash(corner.move(i * 4.61, y), 1.56, 2.04, casement);
            }
            pediment(corner.move(0., 15.56, .21), 14.02, 4.83, .93, Relief::ornaments);
        }
    }
    invalidesGate(b);
    for (double s : {-1., 1.})
        for (int j = 0; j < 5; j++) {
            double z = -80.4 - 6.35 * j, low = -3.63 - j * .193;
            for (int i = 0; i < 4; i++) {
                double x = s * (14.6 + i * 13.61);
                double y = low + .018 * std::abs(x) - .024 * x;
                yew(b, {x, y, z}, i == 0 ? 2.93 : 3.56);
            }
        }
}

// Framework of the Nef. The four roofs meet a curved crossing. Building
// that transition explicitly avoids the hard seams of intersecting
// cylinders and leaves the glazed apses rounded at both ends.
constexpr Paint lattice{0x718182, steel}, truss{0x536664, steel}, verdigris{0x43847a, steel},
    greyGlass{0x838f96, glass}, skyGlass{0x879ca5, glass};

void muntin(Builder& b, Vec3 a, Vec3 c, Vec3 normal, double w, Paint m) {
    Vec3 edge = unit(cross(normal, c - a));
    b.panel((a + c) * .5 + normal * .031, edge * (w * .5), (c - a) * .5, m);
}

void nefRoof(Builder& b) {
    constexpr double r = 22.01, spring = 21.44, rise = 15.73;
    constexpr int steps = 20;
    for (Vec3 n : {east, south, west, north}) {
        bool longArm = n.z != 0.;
        Vec3 t = cross(up, n);
        double end = longArm ? 91.67 : n.x > 0. ? 43.37 : 69.5;
        double length = end - r;
        int bays = longArm ? 6 : n.x > 0. ? 2 : 4;
        auto at = [&](int i, double z) {
            double theta = pi * i / steps;
            return up * (spring + rise * std::sin(theta)) + n * z - t * (r * std::cos(theta));
        };
        // Rise into the hub on a shorter, rounder curve toward the edges.
        auto haunch = [&](int i, int j) {
            double theta = pi * i / steps;
            Vec3 p = n * r - t * (r * std::cos(theta));
            Vec3 q = unit(p) * 16.96;
            double a = .5 * pi * j / 5.;
            return p + (q - p) * (1. - std::cos(a)) +
                   up * (spring + rise * (std::sin(theta) + (1. - std::sin(theta)) * std::sin(a)) +
                         1.28 * (1. - std::cos(a)));
        };
        for (int i = 0; i < steps; i++) {
            Vec3 a = at(i, end), c = at(i + 1, end), d = at(i + 1, r), e = at(i, r);
            b.quad(a, c, d, e, (i % 4) ? greyGlass : skyGlass);
            Vec3 normal = unit(cross(c - a, e - a));
            muntin(b, a, e, normal, .119, truss);
            for (int j = 0; j <= bays * 4; j++) {
                double z = r + length * j / (bays * 4.);
                if (j % 4 == 0) {
                    b.beam(at(i, z), at(i + 1, z), .39, .37, lattice);
                    if (j > 0 && j < bays)
                        b.beam(at(i, z - .71), at(i + 1, z - .71), .159, .22, truss);
                } else
                    muntin(b, at(i, z), at(i + 1, z), normal, .103, truss);
            }
            for (int j = 0; j < 5; j++) {
                auto p = haunch(i, j), q = haunch(i + 1, j), v = haunch(i, j + 1);
                b.quad(p, q, haunch(i + 1, j + 1), v, greyGlass);
                auto insetNormal = unit(cross(q - p, v - p));
                if (i % 5 == 0)
                    b.beam(p, v, .42, .48, lattice);
                else
                    muntin(b, p, v, insetNormal, .119, truss);
                muntin(b, p, q, insetNormal, .147, lattice);
            }
            if (!longArm) {
                Vec3 center = n * end + up * spring;
                b.triangle(center, c, a, skyGlass);
                if (n.x > 0.) {
                    for (double k : {.345, .598, .827, .942}) {
                        auto bar = [&](Vec3 p) { return center + (p - center) * k + east * .44; };
                        b.tube(bar(a), bar(c), .094, lattice, 5);
                    }
                }
                if (i % 2 == 0)
                    b.tube(center, a, .133, truss, 6);
                if (n.x > 0.) {
                    // The east lunette has two distinct green ribs.
                    auto rib = [&](Vec3 p, double k) { return center + (p - center) * k + east * .78; };
                    for (double k : {1.03, .866})
                        b.beam(rib(a, k), rib(c, k), .71, .53, verdigris);
                    b.quad(a + n * .44, rib(a, 1.04), rib(c, 1.04), c + n * .44, truss);
                }
            }
        }
        Vec3 ridge = up * (spring + rise + .24);
        b.beam(n * r + ridge, n * end + ridge, 1.41, .47, truss);
        if (!longArm)
            continue;
        auto apse = [&](int i, int j) {
            double theta = pi * i / steps, v = pi * j / 20.;
            return n * (end + 10.81 * std::sin(theta) * std::cos(v)) -
                   t * (r * std::cos(theta) * std::cos(v)) + up * (spring + rise * std::sin(v));
        };
        for (int i = 0; i < steps; i++)
            for (int j = 0; j < 10; j++) {
                Vec3 p = apse(i, j), q = apse(i + 1, j), c = apse(i, j + 1);
                if (j == 9)
                    b.triangle(p, q, c, greyGlass);
                else
                    b.quad(p, q, apse(i + 1, j + 1), c, greyGlass);
                Vec3 normal = unit(cross(q - p, c - p));
                if (i % 5 == 0)
                    b.beam(p, c, .39, .42, lattice);
                else
                    muntin(b, p, c, normal, .13, truss);
                muntin(b, p, q, normal, .146, lattice);
            }
    }
    b.tube(up * 38.39, up * 38.94, 17.04, truss, 40, true);
    dome(b, up * 38.92, 16.92, 6.08, 12, greyGlass, lattice, false);
    b.tube(up * 44.54, up * 45.12, 6.95, lattice, 24, true);
    b.taper(up * 45.01, up * 48.65, 8.58, 8.58, 3.58, 3.58, lattice);
    b.tube(up * 48.47, up * 53.37, 1.57, truss, 12, true);
    for (double y : {48.83, 51.17, 53.24})
        b.tube(up * y, up * (y + .38), 2.08, lattice, 12, true);
    b.taper(up * 53.37, up * 56.71, 2.76, 2.76, .38, .38, lattice);
    tricolour(b, up * 56.42);
}

void glazedEnds(Builder& b, double s) {
    // Shallow curved stone peristyle, progressively inset glass and
    // a lower pitch on either side of the main roof.
    double offset = s > 0. ? 2.11 : -2.11;
    auto point = [&](double x, double h, double inset) {
        double z = 117.84 - .00826 * x * x - inset;
        return Vec3{x, h, offset + s * z};
    };
    for (int j = -6; j < 6; j++) {
        double x = j * 5.66;
        Vec3 p = point(x, .0, .0), q = point(x + 5.66, .0, .0);
        Vec3 n = unit(cross(q - p, up)) * s;
        Front f{b, (p + q) * .5 - n * 4.66, n};
        f.rib(0., 6.64, -3.41, length(q - p) + .39, 23.94, 7.12, parisStone);
        f.ledge(0., .87, .08, length(q - p) + .32, 3.14, 4.98, cut);
        sash(f.move(0., 4.26, .18), 3.24, 9.83, casement);
        f.ledge(0., 16.23, .02, length(q - p) + .36, 2.06, 4.94, parisStone);
        f.ledge(0., 17.67, .04, length(q - p) + .64, .71, 5.36, cut);
        f.ledge(0., 18.46, .0, length(q - p) + .36, 1.02, 4.73, honey);
        column(b, p - n * .79 + up * 2.44, 12.89, .666);
        if (j == 5)
            column(b, q - n * .79 + up * 2.44, 12.89, .666);
        Vec3 a = point(x, 19.16, 1.21), c = point(x + 5.66, 19.16, 1.21);
        auto inner = [&](double x) { return Vec3{x * .69, 22.09, (101.63 - .00644 * x * x) * s}; };
        if (s > 0.)
            b.quad(a, c, inner(x + 5.66), inner(x), skyGlass);
        else
            b.quad(c, a, inner(x), inner(x + 5.66), skyGlass);
        b.beam(a, inner(x), .18, .24, lattice);
    }
    for (double x : {-35.71, 35.71}) {
        auto p = point(x, 0., 5.21);
        b.box(p + up * 7.46, 9.21, 22.59, 11.86, parisStone);
        cornice(b, p + up * 19.02, 9.21, 11.86);
        auto g = Front{b, p + south * (s * 5.93), south * s};
        sash(g.move(0., 3.22), 3.14, 11.69, pane);
        pediment(g.move(0., 17.51), 9.46, 2.23, .72, Relief::ornaments);
    }
}

void grandPortico(Builder& b) {
    Front f{b, {40.18, 0., .49}, east};
    for (double side : {-1., 1.}) {
        // Six columns on the projecting front, paired in two central
        // piers. The side galleries continue to the bronze quadrigas.
        for (double x : {4.63, 7.47, 16.53}) {
            double pos = side * x;
            f.ledge(pos, 2.25, 6.37, 3.17, 4.02, 4.03, parisStone);
            f.ledge(pos, 4.26, 6.47, 3.43, .63, 4.23, cut);
            column(b, f.at(pos, 4.44, 8.98), 16.69, 1.113);
        }
        double x = side * 25.09;
        f.rib(x, 9.56, 8.14, 13.89, 27.72, 16.54, parisStone);
        Front wing = f.move(x, 0., 16.41);
        for (double s : {-1., 1.}) {
            column(b, wing.at(5.21 * s, 3.54, .72), 17.83, 1.11);
            finial(b, wing.at(5.73 * s, 25.78, -.84), 3.18, s < 0. ? 1 : 2, cut);
        }
        sash(wing.move(0., 7.29, .08), 3.36, 8.22, casement);
        wing.ledge(0., 16.44, .07, 4.55, .68, 1.11, cut);
        pediment(wing.move(0., 17.29, .26), 5.73, 1.76, 1.24, Relief::ornaments);
        wing.ledge(0., 1.58, .08, 8.41, 3.96, 2.86, cut);
        wing.ledge(0., 4.18, .09, 6.26, 1.46, 2.62, honey);
        for (int j = -1; j <= 1; j++)
            finial(b, wing.at(j * 1.39, 4.74, 1.58), j ? 3.61 : 5.14, j + 2, parisStone);
        auto center = f.at(x, 24.21, 8.14);
        cornice(b, center, 17.85, 15.11);
        b.taper(center + up * .26, center + up * 5.68, 14.11, 12.41, 7.86, 6.84, cut);
        auto plaque = wing.at(0., 27.43, -2.03);
        b.tube(plaque, plaque + east * 1.49, 1.98, cut, 16, true);
        b.tube(plaque + east * 1.47, plaque + east * 1.77, 1.65, honey, 16, true);
        for (int j = -1; j <= 1; j++) {
            auto base = center + up * 5.65 + south * (1.68 * j);
            finial(b, base, j ? 5.26 : 7.49, j + 2, parisStone);
            if (j)
                b.tube(base + up * 3.88, base + up * 7.95 + south * (1.59 * j), .087, bronze, 6);
        }
        Front row = f.move(side * 67.07, 0.);
        row.rib(0., .93, 4.97, 70.13, 3.27, 10.13, parisStone);
        row.ledge(0., 2.63, .04, 70.14, .44, 10.36, cut);
        row.ledge(0., 17.04, .04, 70.34, 2.59, 10.37, parisStone);
        row.ledge(0., 18.49, .03, 70.83, .62, 10.81, cut);
        row.ledge(0., 19.06, .03, 70.13, .69, 10.31, honey);
        for (int i = 0; i < 12; i++) {
            double u = side * (i - 5.5) * 5.68;
            column(b, row.at(u, 2.84, 8.98), 13.05, .743);
            sash(row.move(u, 5.1), 2.84, 8.02, casement);
            if (i % 2)
                finial(b, row.at(u, 19.56, 8.89), 2.36, i, cut);
        }
        for (int j = -34; j <= 34; j++)
            row.ledge(.977 * j, 17.82, 10.33, .389, .59, .35, cut);
        Vec3 plinth = f.at(side * 98.27, 19.56, 5.52);
        b.box(plinth + up * .76, 10.86, 1.57, 8.53, honey);
        b.box(plinth + up * 1.71, 11.21, .42, 8.96, cut);
        quadriga({b, plinth + up * 1.86, unit(east + f.across * (side * .66))}, 2.32, verdigris);
    }
    f.ledge(0., 21.83, .01, 37.17, 2.33, 10.94, parisStone);
    f.ledge(0., 22.94, .07, 37.51, .55, 11.47, cut);
    f.ledge(0., 23.72, .07, 37.17, 1.03, 11.11, honey);
    for (int j = -19; j <= 19; j++)
        f.ledge(j * .936, 22.41, 10.91, .47, .437, .41, honey);
    for (int i = -1; i <= 1; i++) {
        auto g = f.move(i * 12.16, 0.);
        sash(g.move(0., 1.61), 5.13, 6.83, bronze);
        archHead(g.move(0., 10.41), 3.16, pane);
        g.ledge(0., 8.98, .04, 5.96, .63, .75, cut);
        for (double s : {-1., 1.}) {
            g.ledge(s * 3.27, 6.11, .02, .55, 9.73, .28, parisStone);
            g.ledge(s * 3.27, 10.38, .25, .98, .42, .29, cut);
        }
        g.ledge(0., 14.28, .01, 7.92, .29, .41, cut);
        g.ledge(0., 17.36, .04, 6., 3.17, .37, honey);
        g.ledge(0., 17.36, .41, 5.58, 2.82, .08, cut);
        for (int j = -4; j <= 4; j++)
            g.face(j * .511, 4.74, .21, .037, 5.78, brass);
        for (double s : {-1., 1.})
            g.face(s * 2.57, 4.89, .16, .15, 6.21, brass);
        g.face(0., 4.94, .16, .16, 6.26, brass);
        for (double h : {2.29, 5.27, 7.66})
            g.face(0., h, .19, 5.22, .14, brass);
    }
    for (int i = 0; i < 12; i++)
        f.rib(0., 1.46 - .217 * i, 7.85 + .174 * i, 38.42, .32, 15.69 + .352 * i, cut);
}

void grandPalais(Builder& b) {
    b.box({-.13, 6.97, .44}, 80.62, 23.66, 203.69, parisStone);
    b.box({.17, 19.99, 0.}, 56.41, 3.53, 191.84, truss);
    b.box({-17.59, 19.91, .38}, 115.55, 3.23, 58.65, lattice);
    // The link meets the angled eastern wall of the Palais d'Antin.
    b.box({-72.12, 6.51, 2.11}, 65.59, 21.83, 101.64, parisStone);
    b.box({-90.01, 17.45, 2.11}, 28.76, .091, 101.64, pewter);
    for (double s : {-1., 1.}) {
        glazedEnds(b, s);
        Front link{b, {-67.21, 0., 2.11 + s * 50.82}, south * s};
        for (int j = -4; j <= 4; j++) {
            sash(link.move(j * 5.52, 4.82), 2.71, 8.18, casement);
            link.ledge(j * 5.52 + 2.59, 8.84, .07, 1.37, 12.77, .44, cut);
        }
        link.ledge(0., 16.73, .07, 55.84, 1.17, .84, cut);
        Front back{b, {-40.44, 0., s * 75.62}, west};
        for (int j = -4; j <= 4; j++) {
            double x = j * 5.31;
            sash(back.move(x, 4.31), 2.51, 9.12, casement);
            column(b, back.at(x + 2.51, 2.83, .54), 13.47, .659);
        }
        back.ledge(0., 17.43, .01, 51.93, 1.46, 1.69, cut);
        // A line of stone and glass down either side of the vaulted arm.
        for (double x : {-1., 1.}) {
            Vec3 a{x * 22.02, 21.81, s * 27.42}, c{x * 22.02, 21.81, s * 94.01},
                d{x * 39.98, 18.85, s * 100.82}, e{x * 39.98, 18.85, s * 27.42};
            if (x * s > 0.)
                b.quad(a, c, d, e, skyGlass);
            else
                b.quad(c, a, e, d, skyGlass);
            for (int i = 0; i <= 16; i++) {
                double t = i / 16.;
                b.beam(a + (c - a) * t, e + (d - e) * t, .184, .18, lattice);
            }
        }
        b.taper({-62.47, 17.5, 2.13 + s * 37.47}, {-62.47, 20.62, 2.13 + s * 37.47}, 49.43, 24.55, 41.18,
                15.47, pewter);
        b.box({-62.47, 20.78, 2.13 + s * 37.47}, 40.82, .41, 15.52, skyGlass);
    }
    nefRoof(b);
    grandPortico(b);
}

// Face the separate western hall onto Avenue Franklin D. Roosevelt.
// The slight change of axis between this hall and the Nef also appears
// in the shaping of the central connection between them.
void palaisAntin(Builder& b) {
    b.box({1.27, 6.52, 0.}, 42.71, 22.07, 147.25, cut);
    cornice(b, {1.27, 17.68, 0.}, 42.71, 147.25);
    b.tube(up * 16.71, up * 19.19, 15.38, parisStone, 32, true);
    dome(b, up * 19.14, 14.34, 8.81, 8, slate, pewter, false);
    b.tube(up * 26.71, up * 27.23, 7.12, pewter, 24, true);
    dome(b, up * 27.21, 6.91, 2.27, 8, greyGlass, lattice, false);
    for (double side : {-1., 1.}) {
        auto p = Vec3{1.21, 17.97, side * 41.61};
        b.taper(p, p + up * 3.64, 41.14, 48.18, 33.51, 42.76, pewter);
        b.box(p + up * 3.79, 32.89, .397, 41.84, greyGlass);
        for (int j = -5; j <= 5; j++)
            b.box(p + Vec3{j * 2.94, 3.97, .0}, .137, .131, 41.87, lattice);
        for (double s : {-1., 1.}) {
            Front wall{b, {1.27 + 21.355 * s, 0., 38.87 * side}, east * s};
            wall.ledge(0., 1.81, .01, 47.61, 3.42, 1.86, parisStone);
            wall.ledge(0., 15.84, .07, 48.16, 1.66, 2.26, cut);
            wall.ledge(0., 17.22, .04, 48.72, .711, 2.29, cut);
            for (int j = -4; j <= 4; j++) {
                double x = j * 5.13;
                sash(wall.move(x, 4.87), 2.82, 8.28, casement);
                if (s < 0.)
                    column(b, wall.at(x + 2.59, 3.49, 1.14), 11.77, .62);
            }
        }
        Vec3 end{1.12, 0., side * 65.19};
        b.box(end + up * 6.1, 45.06, 22.61, 17.74, parisStone);
        cornice(b, end + up * 18.17, 45.06, 17.74);
        for (double s : {-1., 1.}) {
            Vec3 base = end + east * (s * 13.54);
            b.box(base + up * 16.97, 15.38, 3.23, 15.14, cut);
            dome(b, base + up * 18.62, 7.41, 5.44, 6, slate, pewter, true);
            b.box(base + up * 24.08, 3.91, .52, 3.84, seam);
            finial(b, base + up * 24.37, 2.31, 1, bronze);
            Front shortEnd{b, base + east * (s * 8.99), east * s};
            for (int i = -1; i <= 1; i++)
                sash(shortEnd.move(i * 4.21, 4.67), 2.06, 7.94, pane);
        }
        Front g{b, end + south * (side * 8.87), south * side};
        for (int j = -4; j <= 4; j++) {
            sash(g.move(j * 4.81, 4.98), 2.03, 8.17, casement);
            column(b, g.at(j * 4.81 + 2.27, 3.11, .61), 11.85, .55);
        }
        g.ledge(0., 2.12, -.12, 45.36, 2.12, 1.48, cut);
        g.ledge(0., 15.54, -.04, 45.36, 1.3, 1.53, cut);
        pediment(g.move(0., 18.26, .06), 18.38, 4.39, .88, Relief::ornaments);
    }
    Front f{b, {-24.91, 0., 0.}, west};
    f.rib(0., 6.81, -2.49, 32.52, 24.31, 5.39, cut);
    for (double s : {-1., 1.}) {
        for (double x : {6.37, 8.92, 13.31, 15.49}) {
            column(b, f.at(x * s, 3.37, 1.31), 13.98, .83);
        }
        f.ledge(s * 10.74, .63, .0, 11.24, 5.77, 2.63, parisStone);
        f.ledge(s * 10.74, 3.49, .0, 11.83, .36, 2.94, cut);
        f.ledge(s * 10.74, 17.69, .0, 11.24, 1.32, 2.53, parisStone);
        f.ledge(s * 10.74, 18.56, .01, 11.83, .419, 2.94, cut);
        f.ledge(s * 10.74, 19.59, .0, 10.36, 1.96, 2.09, honey);
        finial(b, f.at(s * 10.74, 3.81, 2.26), 5.48, s < 0. ? 1 : 2, bronze);
    }
    f.ledge(0., 17.49, .24, 12.13, .86, .341, parisStone);
    f.ledge(0., 19.55, .19, 15.63, 2.42, .846, honey);
    f.ledge(0., 21.13, .0, 16.08, .68, 1.46, cut);
    sash(f.move(0., 3.41, .27), 5.23, 6.48, pane);
    f.ledge(0., 9.97, .24, 6.74, .37, .39, cut);
    archHead(f.move(0., 11.29, .26), 4.61, honey);
    for (int i = -2; i <= 2; i++)
        finial(b, f.at(i * 1.18, 11.33, 1.09), i ? 1.61 : 3.39, i + 2, parisStone);
    for (int j = 0; j < 17; j++)
        f.rib(0., 3.32 - j * .206, 1.31 + j * .169, 10.77, .243, 2.43 + j * .338, cut);
}

// Gilded Art Nouveau gate of the Petit Palais. Flanking arches are cut
// stone, the outer one extends back to the dome as a half-cylinder.
void goldenGate(Builder& b) {
    constexpr Paint gilding{0xe5ba54, steel}, iron{0x877944, steel};
    Front f{b, {-39.72, 0., 0.}, west};
    f.rib(0., 6.76, -2.88, 15.96, 21.46, 5.94, parisStone);
    for (int i = 0; i < 22; i++) {
        double y = 3.72 - i * .171;
        f.rib(0., y, 1.05 + i * .184, 11.82, .266, 2.03 + i * .369, cut);
    }
    for (double x : {-4.91, -1.72, 1.72, 4.91}) {
        b.tube(f.at(x, 4.74, 1.91), f.at(x, 1.13, 9.77), .033, iron, 6);
        for (double k : {.03, .33, .66, .98})
            b.tube(f.at(x, 3.65 - k * 3.61, 1.91 + k * 7.86), f.at(x, 4.74 - k * 3.61, 1.91 + k * 7.86), .028,
                   iron, 5);
    }
    for (double s : {-1., 1.}) {
        auto p = f.move(s * 8.64, 0., .96);
        p.rib(0., 6.07, -1.54, 5.31, 19.18, 6.22, cut);
        for (double x : {-1.14, 1.14})
            column(b, p.at(x, 4.42, 2.25), 10.71, .828);
        for (double y : {.73, 1.78, 2.76, 3.61, 4.15}) {
            p.ledge(0., y, .43, 4.89, .71, 3.09, parisStone);
        }
        p.ledge(0., 15.23, .21, 5.68, .74, 3.31, cut);
        for (int k = 0; k < 7; k++)
            p.ledge(0., -.22 + k * .61, 3.52, 5.31, .139, .17, honey);
        p.ledge(0., 16.17, .08, 5.85, .83, 3.63, honey);
        p.ledge(0., 16.74, .01, 6.18, .49, 3.82, cut);
        finial(b, p.at(1.83 * s, 17.04, 2.33), 3.75, s < 0. ? 1 : 2, cut);
        p.ledge(0., .78, 3.21, 4.47, 1.94, 3.37, cut);
        p.ledge(0., 1.84, 3.18, 4.79, .38, 3.63, parisStone);
        for (int i = -1; i <= 1; i++)
            finial(b, p.at(i * .95, 2.11, 5.36), i ? 2.61 : 3.43, i + 2, parisStone);
        for (double x : {3.13, 3.91, 4.74})
            p.ledge(-s * x, 9.78, .17, .29, 12.67, .42, cut);
    }
    constexpr double spring = 13.39;
    f.face(0., 8.6, .19, 6.72, 9.79, pane);
    archHead(f.move(0., spring, .14), 3.36, pane);
    for (double x : {-3.29, -1.98, 0., 1.98, 3.29}) {
        f.face(x, 8.63, .32, .119, 9.91, gilding);
        double h = std::sqrt(3.34 * 3.34 - x * x);
        f.face(x, spring + h * .5, .32, .091, h, iron);
    }
    for (double y : {4.11, 5.59, 7.41, 9.87, 13.46})
        f.face(0., y, .32, 6.58, .077, gilding);
    f.face(0., 6.85, .346, 2.37, 6.17, bronze);
    for (int k = -1; k <= 1; k++)
        f.face(1.13 * k, 6.46, .373, .114, 5.19, gilding);
    for (double y : {4.16, 5.94, 7.41, 9.04})
        f.face(0., y, .383, 2.24, .131, gilding);
    for (int i = 0; i < 36; i++) {
        double a = i * pi / 18.;
        Vec3 n = f.across * std::sin(a) + up * std::cos(a);
        Vec3 t = f.across * std::cos(a) - up * std::sin(a);
        b.panel(f.at(0., 11.76, .47) + n * .637, t * .046, n * .582, gilding);
        b.panel(f.at(0., 11.76, .48) + n * .978, t * .118, n * .058, gilding);
    }
    b.tube(f.at(0., 11.76, .44), f.at(0., 11.76, .61), .368, iron, 12, true);
    b.tube(f.at(0., 11.76, .59), f.at(0., 11.76, .67), .26, gilding, 12, true);
    for (double sign : {-1., 1.}) {
        for (int i = 0; i < 6; i++) {
            auto scroll = [&](int j) {
                double a = j * .56, r = .534 - j * .018;
                return f.at(sign * (2.57 + r * std::cos(a)), 4.64 + 1.46 * i + .633 * std::sin(a), .405);
            };
            for (int j = 0; j < 14; j++)
                b.tube(scroll(j), scroll(j + 1), .054, gilding, 5);
        }
        for (double crown : {8.27, 8.91, 9.39, 11.25}) {
            auto arch = [&](int j) {
                double a = j * pi / 24.;
                return f.at(sign * 2.59 * std::cos(a), crown + 2.63 * std::sin(a), .42);
            };
            for (int j = 0; j < 12; j++)
                b.tube(arch(j), arch(j + 1), .07, gilding, 6);
        }
        b.tube(f.at(.0, 10.86, .57), f.at(sign * 1.36, 12.98, .57), .088, gilding, 6);
        finial(b, f.at(sign * 2.14, 16.21, 1.25), 2.71, sign < 0. ? 1 : 2, cut);
    }
    for (int j = 0; j < 24; j++) {
        auto arch = [&](int i, double r, double y, double z) {
            double a = pi * i / 24.;
            return f.at(-r * std::cos(a), y + r * std::sin(a), z);
        };
        auto u = arch(j, 9.13, 16.1, 4.48), v = arch(j + 1, 9.13, 16.1, 4.48);
        auto a = arch(j, 7.19, 16.1, 4.48), c = arch(j + 1, 7.19, 16.1, 4.48);
        b.quad(u, v, v + east * 7.89, u + east * 7.89, slate);
        b.quad(a, c, v, u, cut);
        b.quad(a, a + east * 4.37, c + east * 4.37, c, honey);
        b.beam(u, v, .45, .42, cut);
        b.beam(a, c, .71, .55, parisStone);
        auto p = arch(j, 3.89, spring, .55), q = arch(j + 1, 3.89, spring, .55);
        b.quad(p, q, c + east * 4.36, a + east * 4.36, parisStone);
        b.beam(p, q, .44, .23, cut);
        f.ledge(-8.36 * std::cos((j + .5) * pi / 24.), 16.1 + 8.36 * std::sin((j + .5) * pi / 24.), 4.42, .39,
                .42, .29, parisStone);
    }
    finial(b, f.at(0., 16.91, 1.23), 4.27, 2, cut);
    // Small entrance terrace. Stay on the museum side of the avenue.
    auto pave = [](double x, double z) { return Vec3{x, .266 - .005 * x - .015 * std::abs(z), z}; };
    auto a = pave(-43., -12.18), c = pave(-68.11, -12.18), d = pave(-68.11, 12.18), e = pave(-43., 12.18);
    b.quad(a, c, d, e, honey);
    for (double side : {-1., 1.}) {
        Vec3 q = pave(-68.11, side * 12.18), u = pave(-43., side * 12.18);
        b.beam(q - up * .35, u - up * .35, .374, .776, parisStone);
        b.beam(q - up * .425, q - south * (12.18 * side) - up * .425, .37, .853, honey);
        lantern(b, pave(-59.31, side * 11.82), 1.23);
        lantern(b, pave(-49.42, side * 11.82), 1.17);
    }
}

void smallPalaceCourt(Builder& b) {
    // Half-circle garden on the plan axis. Project its outer walls to the
    // three sides of the trapezium, meeting the diagonal gallery roofs.
    Vec3 center{-10.95, 0., 0.};
    constexpr int count = 22;
    auto dir = [](int i) { return ring((double(i) / count - .5) * pi); };
    auto wall = [&](Vec3 n) {
        double distance = 63.12 / (std::abs(n.z) + n.x * .384);
        if (n.x > .01)
            distance = std::min(distance, 53.94 / n.x);
        return center + n * distance;
    };
    for (int i = 0; i < count; i++) {
        Vec3 n = dir(i), m = dir(i + 1), a = center + n * 30.74, c = center + m * 30.74;
        auto u = wall(n), v = wall(m);
        b.quad(c - up * 3.7, a - up * 3.7, a + up * 12.89, c + up * 12.89, cut);
        b.quad(u - up * 3.7, v - up * 3.7, v + up * 12.89, u + up * 12.89, parisStone);
        b.quad(a + up * 12.89, u + up * 12.89, v + up * 12.89, c + up * 12.89, pewter);
        b.beam(u + up * 12.83, v + up * 12.83, .89, .574, cut);
        auto x = center + n * 26.47, y = center + m * 26.47;
        b.beam(x + up * 10.51, y + up * 10.51, 1.04, 2.37, parisStone);
        b.beam(x + up * 11.79, y + up * 11.79, 1.27, .471, cut);
        b.quad(x + up * 12.03, a + up * 13.66, c + up * 13.66, y + up * 12.03, slate);
        b.quad(x + up * 9.87, y + up * 9.87, c + up * 9.87, a + up * 9.87, parisStone);
        b.beam(x + up * .59, y + up * .59, 1.06, 2.79, cut);
        auto inner = unit(n + m) * -1.;
        auto court = Front{b, (x + y) * .5, inner};
        if (i % 2 == 0) {
            for (double s : {-1., 1.})
                column(b, x + cross(up, inner) * (s * .648) + up * 1.93, 7.61, .42, bronze);
            for (double s : {-1., 1.})
                b.tube(court.at(s * 2.69, 9.34, .09), court.at(0., 8.53, .18), .112, brass, 5);
        }
        sash({b, (a + c) * .5 + up * 3.21, inner}, 1.83, 5.67, casement);
        auto outside = Front{b, (u + v) * .5, cross(unit(v - u), up)};
        for (double h : {1.19, 5.94}) {
            double w = length(u - v);
            int bays = std::max(1, int(std::round(w / 5.14)));
            for (int j = 0; j < bays; j++)
                sash(outside.move(((j + .5) / bays - .5) * w, h), 1.86, 3.59, pane);
        }
        // Elevated skylights follow the bend of the gallery.
        auto raised = [](Vec3 a, Vec3 c, double k) {
            return a + (c - a) * k + up * (k < .22 || k > .89 ? 13.08 : 16.48);
        };
        for (int k = 0; k < 3; k++) {
            constexpr double level[]{.09, .29, .79, .95};
            auto p = raised(a, u, level[k]), q = raised(c, v, level[k]);
            auto l = raised(a, u, level[k + 1]), r = raised(c, v, level[k + 1]);
            b.quad(p, l, r, q, k == 1 ? skyGlass : pewter);
            b.beam(p, l, .162, .212, lattice);
        }
    }
    for (double s : {-1., 1.}) {
        auto p = Vec3{-14.08, 0., s * 44.06};
        b.box(p + up * 4.64, 7.41, 16.82, 36., parisStone);
        b.taper(p + up * 13.05, p + up * 16.23, 7.63, 36., 7.51, 31.32, pewter);
        auto tip = Vec3{38.48, 0., s * 34.03};
        b.tube(tip - up * 4., tip + up * 14.36, 7.29, cut, 18, true);
        b.tube(tip + up * 14.24, tip + up * 15.01, 7.72, parisStone, 18, true);
        dome(b, tip + up * 14.97, 7.22, 6.16, 6, slate, seam, false);
        steeple(b, tip + up * 21.1, .62, seam);
    }
    for (double z : {-15., 15.}) {
        auto p = Vec3{-8.41, 0., z};
        b.tube(p - up * 1.12, p + up * .42, 4.51, honey, 24, true);
        b.tube(p + up * .36, p + up * .47, 4.05, skylight, 24, true);
        for (auto x : {-5.41, 5.41})
            yew(b, p + east * x, 1.89);
    }
    yew(b, {4.21, 0., 0.}, 3.);
    yew(b, {-3.21, 0., 5.57}, 2.33);
    yew(b, {-3.21, 0., -5.57}, 2.43);
}

void petitPalais(Builder& b) {
    smallPalaceCourt(b);
    Vec3 axis{-27.73, 0., 0.};
    b.box(axis + up * 5.97, 17.28, 21.54, 120.98, cut);
    cornice(b, axis + up * 16.58, 17.28, 120.98);
    b.taper(axis + up * 16.82, axis + up * 21.74, 17.53, 117.13, 7.19, 112.43, slate);
    b.box(axis + up * 21.81, 7.29, .27, 111.18, pewter);
    for (double sign : {-1., 1.}) {
        Front f{b, {-36.37, 0., sign * 29.46}, west};
        f.ledge(0., 1.84, .0, 36.03, 4.11, 1.66, cut);
        f.ledge(0., 3.92, .0, 36.51, .484, 1.93, parisStone);
        f.ledge(0., 14.42, .03, 36.17, 1.23, 1.92, cut);
        f.ledge(0., 15.26, .04, 36.11, .28, 2.37, cut);
        f.ledge(0., 16.2, .03, 36.09, 1.28, 1.79, parisStone);
        for (int j = 0; j < 9; j++) {
            double x = 4.08 * (j - 4.);
            column(b, f.at(x, 4.08, .926), 9.75, .606);
            if (j == 8)
                continue;
            sash(f.move(x + 2.04, 4.64), 2.32, 7.51, casement);
            f.face(x + 2.04, 1.93, 1.71, 1.86, 2.63, pane);
            f.ledge(x + 2.04, 5.14, .07, 2.76, .49, .42, parisStone);
            f.ledge(x + 2.04, 15.96, 1.79, 2.74, .77, .19, carved);
            finial(b, f.at(x + 2.04, 16.86, 1.02), 1.79, j, cut);
            sash({b, {-19.09, 4.73, sign * 29.46 + x + 2.04}, east}, 2.33, 7.33, pane);
        }
        Vec3 p = axis + south * (sign * 54.32);
        b.box(p + up * 6.61, 23.27, 20.47, 15.55, cut);
        cornice(b, p + up * 17.01, 23.27, 15.55);
        mansard(b, p + up * 17.24, 23.17, 15.51, 7.95, slate);
        auto face = Front{b, p + west * 11.635, west};
        for (int j = -1; j <= 1; j++)
            sash(face.move(j * 3.83, 5.48), 2.34, 7.51, pane);
        for (double s : {-1., 1.})
            column(b, face.at(s * 5.94, 3.67, .61), 10.46, .682);
        pediment(face.move(0., 14.97, .21), 14.37, 4.67, .94, Relief::ornaments);
        for (double x : {-5.41, 5.41})
            finial(b, p + east * x + up * 24.97, 2.23, 1, seam);
        auto end = Front{b, p + south * (sign * 7.775), south * sign};
        for (int j = -2; j <= 2; j++)
            sash(end.move(4.31 * j, 5.11), 2.29, 8.18, pane);
    }
    b.tube(axis - up * 3.02, axis + up * 17.11, 11.71, parisStone, 32, true);
    b.tube(axis + up * 17.08, axis + up * 17.96, 12.99, cut, 32, true);
    dome(b, axis + up * 17.94, 12.52, 11.36, 8, slate, pewter, true);
    steeple(b, axis + up * 29.24, 1.25, seam, bronze);
    goldenGate(b);
}

// Ornaments along the axis between the two Gabriel façades, the Luxor
// obelisk and the monumental portico of the Palais Bourbon.
void fountain(Builder& b, Vec3 p) {
    constexpr Paint patina{0x47665f, steel}, gilt{0xc69b56, steel}, oxidised{0x23373b, steel},
        rim{0xb59f8b, ashlar}, spray{0xd9e0e3};
    auto disc = [&](double h, double depth, double r, Paint m, int sides = 24) {
        b.tube(p + up * h, p + up * (h + depth), r, m, sides, true);
    };
    auto flange = [&](double y, double r, double y2, double r2, Paint m, int sides = 24) {
        for (int i = 0; i < sides; i++) {
            Vec3 u = ring(i * 2. * pi / sides), v = ring((i + 1) * 2. * pi / sides);
            b.quad(p + u * r + up * y, p + v * r + up * y, p + v * r2 + up * y2, p + u * r2 + up * y2, m);
        }
    };
    disc(-1.61, 1.82, 8.18, rim, 32);
    disc(.18, .78, 7.89, parisStone, 32);
    disc(.94, .15, 8.04, rim, 32);
    disc(1.09, .034, 7.63, {0x819c98, glass}, 32);
    for (int j = 0; j < 32; j++) {
        auto n = ring((j + .5) * pi / 16.);
        Front f{b, p + n * 7.853, n};
        f.face(0., .573, .058, 1.12, .526, carved);
        f.face(0., .573, .074, 1.013, .43, rim);
        if (j % 4 == 0)
            f.ledge(0., .562, -.06, .492, 1.06, .361, cut);
    }
    disc(1.11, .57, 2.16, patina);
    flange(1.67, 2.06, 2.02, 1.39, oxidised);
    disc(2., 2.43, .99, patina, 12);
    flange(4.2, 1.02, 4.53, 2.03, gilt);
    flange(4.53, 2.03, 5.18, 2.92, patina);
    flange(5.18, 2.92, 5.73, 3.39, oxidised);
    disc(5.71, .154, 3.47, gilt);
    disc(5.86, .027, 3.29, skyGlass);
    disc(5.87, 1.14, .76, oxidised, 16);
    flange(7., .73, 7.52, 1.64, patina);
    disc(7.51, .134, 1.71, gilt);
    disc(7.65, .029, 1.59, skyGlass);
    disc(7.68, .61, .357, patina, 12);
    for (int j = 0; j < 6; j++) {
        double a = j * pi / 3.;
        Vec3 n = ring(a);
        auto body = p + n * 1.52 + up * 1.61;
        finial(b, body, 2.43, j, patina);
        b.tube(body + n * .14 + up * 1.08, body + n * .83 + up * .91, .27, gilt, 6);
        b.tube(body + n * .83 + up * .91, body + n * .79 + up * .09, .193, patina, 6);
        finial(b, p + n * .94 + up * 5.78, 1.37, j, gilt);
        Vec3 jet = p + n * 5.98 + up * 1.12;
        finial(b, jet, 1.53, j, patina);
        Vec3 spout = jet - n * .51 + up * 1.22;
        b.tube(jet + up * .89, spout, .174, gilt, 6, true);
        // Static jets terminate in the basin. Thin, angular streaks leave
        // the stone relief and the figures visible from across the square.
        auto stream = [&](int k) {
            double t = k / 15.;
            return spout - n * (t * 2.89) + up * (3.54 * t + 7.21 * t * (1. - t));
        };
        for (int i = 0; i < 15; i++) {
            auto v = stream(i);
            b.tube(v, stream(i + 1), .029, spray, 4);
            for (int k = 0; k < 3; k++) {
                unsigned seed = recipe(unsigned(i * 631 + j * 17 + k));
                double u = int(seed % 37) - 18., w = int((seed >> 11) % 43) - 21.;
                auto q = v + n * (.004 * u) + up * (.005 * w);
                b.panel(q, cross(n, up) * .023, up * .036, {0xd2d7d6});
            }
        }
        for (double sign : {-1., 1.}) {
            auto elbow = jet + cross(n, up) * (.284 * sign) + up * .924;
            b.tube(jet + up * 1.17, elbow, .121, patina, 5);
            b.tube(elbow, spout, .092, patina, 5);
            auto knee = jet + n * .42 + cross(n, up) * (.17 * sign) + up * .47;
            b.tube(jet + up * .61, knee, .182, patina, 6);
            b.tube(knee, knee - n * .098 - up * .44, .113, patina, 6);
        }
        b.tube(spout + n * .083, spout - n * .178, .135, patina, 6, true);
        for (int k = -1; k <= 1; k++) {
            Vec3 u = ring(a + k * .214);
            b.tube(p + u * 3.39 + up * 5.78, p + u * 3.82 + up * 1.14, .023, spray, 4);
            b.tube(p + u * 1.64 + up * 7.57, p + u * 1.91 + up * 5.88, .014, spray, 4);
            b.tube(p + u * 2.26 + up * 4.68, p + u * 2.95 + up * 5.27, .077, gilt, 4);
        }
        // Start the fine spray above the upper rim. Vary the falloff
        // between streams to avoid a regular crown at the tip.
        for (int k = 0; k < 4; k++) {
            auto crest = [&](int i) {
                double t = i / 6.;
                return p + up * (8.18 + (.8 + .13 * std::sin(j * 5.6 + k)) * 4. * t * (1. - t) - .52 * t) +
                       ring(a + k * .248) * ((.55 + .19 * k) * t);
            };
            for (int i = 0; i < 6; i++)
                b.tube(crest(i), crest(i + 1), .028, spray, 4);
        }
    }
}

void concorde(Builder& b) {
    constexpr Paint granite{0xad9688, ashlar}, carving{0x715f56}, pink{0xc5b1a1}, base{0x8b7d73, ashlar},
        goldLeaf{0xe3c478, steel};
    for (int i = 0; i < 4; i++)
        b.box(up * (i * .164 - .81), 9.65 - i * .68, 1.89, 9.65 - i * .68, granite);
    b.taper(up * .602, up * 1.23, 5.32, 5.32, 4.57, 4.57, base);
    b.taper(up * 1.23, up * 6.29, 4.55, 4.55, 4.09, 4.09, base);
    b.box(up * 6.49, 4.77, .46, 4.77, granite);
    b.box(up * 6.82, 4.47, .22, 4.47, carving);
    b.box(up * 7.08, 3.81, .39, 3.81, granite);
    b.taper(up * 7.28, up * 27.57, 2.56, 2.56, 1.71, 1.71, pink);
    b.taper(up * 27.56, up * 30.28, 1.76, 1.76, .028, .028, goldLeaf);
    for (auto n : {east, south, west, north}) {
        Front f{b, {}, n};
        for (int i = -1; i <= 1; i++) {
            auto course = [&](double u, double y) {
                double r = 1.28 - (y - 7.28) * .425 / 20.29;
                return f.at((i * .474 + u) * r, y, r + .027);
            };
            // Shallow relief, abstracted from the three vertical bands
            // of carving. The strokes represent texture, not a transcript.
            auto band = [&](double x, double y, double w, double h, Paint m) {
                b.quad(course(x - w, y - h), course(x + w, y - h), course(x + w, y + h), course(x - w, y + h),
                       m);
            };
            for (double u : {-.196, .196})
                band(u, 17.51, .012, 9.83, carving);
            for (int j = 0; j < 38; j++) {
                double y = 8.13 + j * .509;
                unsigned shape = recipe(unsigned(j + 42 * i + 51));
                double side = (shape & 1) ? .084 : -.084;
                band(-side, y + .12, .049, .081, base);
                band(side, y + .02, .022, .154, carving);
                band(0., y - .193, (shape & 2) ? .125 : .079, .025, base);
            }
        }
        for (int j = 0; j < 8; j++) {
            double y = 5.58 - j * .392;
            f.face(0., y, 2.311 - y * .045, 2.28 - .18 * (j % 3), .094, brass);
        }
        for (double x : {-2.59, 2.59}) {
            auto v = f.at(x, .61, 2.47);
            b.box(v + up * .54, .17, 1.37, .17, bronze);
            b.box(v + up * 1.24, .23, .147, .23, brass);
        }
        for (double y : {1.31, 1.74})
            f.rib(0., y, 2.46, 5.24, .069, .074, bronze);
    }
    fountain(b, {.14, 2.34, -63.63});
    fountain(b, {-.25, -1.02, 64.04});
    for (double s : {-1., 1.})
        for (auto point : {Vec3{12.11 * s, .45, -19.06}, Vec3{12.11 * s, -.44, 19.06},
                           Vec3{12.08 * s, 2.04, -58.14}, Vec3{12.08 * s, -.91, 58.14}})
            lantern(b, point, .82);
}

void palaisBourbon(Builder& b) {
    // Angular front over the steps, twelve Corinthian columns and a low
    // relief pediment. The semicircular debating chamber sits behind it.
    b.box({0., 9.01, -1.46}, 41.66, 24.19, 9.46, parisStone);
    b.box({.53, 7.87, 13.13}, 74.49, 23.93, 20.38, honey);
    cornice(b, {.53, 20.12, 13.13}, 74.49, 20.39);
    for (double s : {-1., 1.}) {
        Front wing{b, {29.12 * s, 0., 2.94}, north};
        for (int i = -1; i <= 1; i++) {
            sash(wing.move(i * 4.66, 3.27), 1.86, 4.63, pane);
            wing.face(i * 4.66, 14.24, .037, 2.43, 4.06, buff);
            wing.ledge(i * 4.66, 16.65, .06, 2.84, .43, .6, cut);
        }
        wing.ledge(0., 10.73, .02, 16.48, .29, .314, cut);
        wing.ledge(0., 18.39, .02, 16.48, .66, .53, cut);
        auto statue = Vec3{s * 19.98, 0., -21.39};
        b.box(statue + up * .42, 3.57, 4.51, 4.16, parisStone);
        b.box(statue + up * 2.71, 3.84, .26, 4.42, cut);
        finial(b, statue + up * 2.84, 3.94, s > 0. ? 1 : 2, cut);
        for (double x : {20.06, 30.79}) {
            auto p = Vec3{s * x, 0., -31.59};
            b.box(p + up * .07, 3.79, 3.31, 4.96, honey);
            b.box(p + up * 1.81, 4.19, .46, 5.21, cut);
            finial(b, p + up * 2.04, 4.1, x > 21. ? 1 : 2, parisStone);
        }
    }
    for (int i = 0; i < 31; i++) {
        double h = 4.18 - i * .172;
        b.box({0., h - .218, -11.75 - i * .356}, 38.67, .449, .361, cut);
    }
    b.box({0., -.19, -9.01}, 41.39, 8.76, 5.97, parisStone);
    for (int i = 0; i < 12; i++) {
        double x = (i - 5.5) * 3.52;
        auto p = Vec3{x, 4.21, -10.45};
        column(b, p, 14.99, .862);
        for (int k = 0; k < 7; k++) {
            auto n = architecture::ring(k * pi / 9. + pi / 6.);
            b.tube(p + n * .847 + up * 1.08, p + n * .847 + up * 13.67, .045, buff, 4);
        }
        b.tube(p + up * 13.89, p + up * 14.46, 1.09, cut, 12, true);
    }
    Front wall{b, {0., 0., -6.19}, north};
    for (double x : {-10.56, 0., 10.56}) {
        sash(wall.move(x, 4.31), 2.51, 4.76, bronze);
        wall.ledge(x, 9.41, .11, 3.49, .56, .46, cut);
        wall.ledge(x, 13.29, .03, 3.42, 3.09, .26, cut);
    }
    b.box({0., 20.24, -9.29}, 42.17, 2.27, 6.51, parisStone);
    cornice(b, {0., 21.62, -4.77}, 42.44, 15.27);
    Front front{b, {0., 21.89, -12.69}, north};
    pediment(front, 43.67, 6.94, .66);
    sculptedRelief(front, 43.67, 6.94, 9);
    for (int i = -19; i <= 19; i++)
        front.ledge(i * 1.061, -.53, .08, .429, .36, .62, cut);
    b.taper({0., 22.09, -4.75}, {0., 28.73, -4.75}, 43.21, 15.26, .43, 15.11, seam);
    Vec3 center{5.31, 0., 17.93};
    b.tube(center + up * 19.66, center + up * 21.59, 14.85, parisStone, 32, true);
    dome(b, center + up * 21.57, 14.73, 2.73, 8, pewter, seam, false);
    b.tube(center + up * 24.23, center + up * 24.59, 6.72, skyGlass, 24, true);
}

// Gabriel gave the twin hôtels matching elevations. The central recessed
// loggias have eleven open arcades below them and the end bays project
// past the Corinthian order. The façades hide different courtyards.
void gabriel(Builder& b, bool marine) {
    double ground = marine ? -1.38 : -1.09;
    Front f{b, {0., ground, 30.91}, south};
    f.rib(0., 7.26, -12.36, 93.18, 24.57, 14.94, parisStone);
    f.rib(0., 6.49, -2.15, 50.08, .74, 5.71, cut);
    f.rib(0., 18.52, -2.35, 50.08, 2.14, 6.19, parisStone);
    f.ledge(0., 6.72, .42, 50.49, .445, .62, cut);
    f.ledge(0., 19.21, .41, 51.32, .41, .85, cut);
    f.ledge(0., 19.79, .39, 51.37, .239, 1.06, cut);
    constexpr double pitch = 4.48, gap = 3.02;
    for (int i = -5; i <= 5; i++) {
        double x = i * pitch;
        auto bay = f.move(x, 0.);
        vault(bay, gap, 3.81, 6.23, 1.76, 8);
        auto back = bay.move(0., 0., -4.89);
        sash(back.move(0., -.37), 2.52, 5.31, i % 3 ? pane : warm);
        sash(back.move(0., 7.64), 1.93, 4.38, casement);
        sash(back.move(0., 14.15), 1.89, 2.44, i % 4 ? casement : warm);
        back.ledge(0., 13.74, .0, 2.17, .38, .39, cut);
        back.ledge(0., 12.39, .0, 2.52, .29, .61, honey);
        for (double y : {7.09, 20.14}) {
            double z = y < 15. ? .33 : .59;
            bay.ledge(0., y, z, pitch, .826, .31, cut);
            for (int k = -3; k <= 3; k++)
                bay.face(k * .473, y, z + .35, .241, .636, carved);
            bay.ledge(0., y + .41, z + .28, pitch, .19, .17, chalk);
        }
    }
    for (int j = -6; j <= 5; j++) {
        double x = (j + .5) * pitch;
        f.rib(x, 1.29, -.88, pitch - gap, 9.87, 1.76, parisStone);
        f.ledge(x, 3.82, -.06, 1.73, .28, .31, cut);
        f.ledge(x, .48, -.03, 1.66, .61, .23, honey);
        column(b, f.at(x, 6.86, .06), 10.59, .623);
        f.ledge(x, 20.11, .04, .936, .94, .83, parisStone);
        for (int k = 1; k <= 6; k++)
            f.face(x, k * .526, .033, 1.44, .037, carved);
    }
    for (double s : {-1., 1.}) {
        auto end = f.move(35.61 * s, 0., 1.61);
        end.rib(0., 7.31, -3.28, 21.96, 24.74, 6.61, parisStone);
        for (double level : {.74, 5.85, 6.66, 17.57, 18.33, 19.14})
            end.ledge(0., level, -.03, 22.29, .34, level > 15. ? 1.33 : .61, cut);
        for (int i = -1; i <= 1; i++) {
            double x = i * 4.08;
            sash(end.move(x, -.24, .059), 2.26, i ? 3.61 : 4.69, soot);
            sash(end.move(x, 7.79, .041), 1.97, 4.31, casement);
            sash(end.move(x, 13.64, .041), 2.01, 2.84, casement);
            end.ledge(x, 12.54, .01, 2.63, .48, .44, cut);
            end.ledge(x, 6.93, .04, 3.02, .339, .42, cut);
            if (i)
                end.ledge(x, 4.57, .09, 1.73, 1.04, .27, honey);
        }
        for (double sign : {-1., 1.}) {
            for (double x : {2.03, 6.08})
                column(b, end.at(sign * x, 6.79, .82), 10.49, .62);
            double x = 8.79 * sign;
            end.ledge(x, 12.27, .01, 3.49, 11.73, .32, cut);
            end.ledge(x, 9.98, .32, 1.65, 2.91, .08, carved);
            archHead(end.move(x, 11.45, .32), .836, carved);
            auto v = end.at(x, 15.06, .29);
            b.tube(v, v + south * .24, 1.04, honey, 12, true);
            b.tube(v + south * .21, v + south * .39, .736, buff, 12, true);
            end.ledge(x, 13.6, .08, 2.87, .36, .93, cut);
            end.ledge(x, 19.84, .0, 3.81, 1.21, 1.29, parisStone);
            finial(b, end.at(x, 20.41, .39), 2.91, sign < 0. ? 1 : 2, buff);
        }
        pediment(end.move(0., 19.36, .95), 14.97, 3.84, 1.11, Relief::figures);
        for (int j = 1; j <= 9; j++)
            end.face(0., j * .58, .078, 21.69, .044, carved);
        end.ledge(0., 4.76, .02, 3.81, .52, 1.42, cut);
        for (double x : {-1.76, 1.76})
            column(b, end.at(x, -.62, .67), 5.18, .359);
    }
    if (marine)
        tricolour(b, f.at(0., 19.74, -2.51));
    else
        for (double s : {-1., 1.})
            tricolour(b, f.at(35.61 * s, 20.11, -3.21));
    // Light courts and rear rooms. The block west of rue Royale extends
    // farther back along rue Boissy d'Anglas than the one opposite.
    auto wing = [&](Vec3 p, double w, double d) {
        b.box(p + up * 7.11, w, 22.97, d, honey);
        cornice(b, p + up * 18.48, w, d);
        mansard(b, p + up * 18.79, w, d, 2.94, pewter);
    };
    for (double side : {-1., 1.}) {
        wing({39.68 * side, 0., -12.01}, 13.81, 46.58);
        for (double sign : {-1., 1.}) {
            Front wall{b, {(39.68 + sign * 6.905) * side, 0., -12.04}, east * (sign * side)};
            int bays = sign > 0. ? 13 : 7;
            auto row = sign > 0. ? wall.move(-8.73 * side, 0.) : wall;
            for (int j = 0; j < bays; j++)
                for (double y : {2.23, 6.91, 11.38, 15.49}) {
                    double x = (j - .5 * (bays - 1)) * 4.57;
                    row.face(x, y, .049, 1.79, 2.94, carved);
                    row.face(x, y, .097, 1.57, 2.71, j % 7 ? pane : casement);
                    if (sign > 0.)
                        row.face(x, y, .12, .103, 2.71, buff);
                }
            row.ledge(0., 4.37, .0, bays * 4.57, .281, .38, cut);
            row.ledge(0., 17.64, .0, bays * 4.57, .441, .54, cut);
        }
        for (int i = -2; i <= 2; i++)
            chimney(b, {side * 42.74, 19.55, -12. + 9. * i}, 4.57, 1.51);
    }
    wing({marine ? -9.45 : 7.21, 0., -9.74}, 11.82, 41.87);
    wing({0., 0., -28.79}, 67.63, 13.03);
    if (!marine) {
        wing({-30.57, 0., -47.09}, 32.33, 23.58);
        Front wall{b, {-46.735, 0., -47.09}, west};
        for (int i = -2; i <= 2; i++)
            for (double y : {1.14, 6.22, 10.84, 14.89})
                sash(wall.move(4.23 * i, y), 1.72, 2.54, pane, false);
    }
    for (double s : {-1., 1.}) {
        Front rear{b, {0., 0., s < 0. ? -35.305 : 11.079}, north};
        for (int j = -7; j <= 7; j++)
            for (double y : {3.45, 8.73, 14.21}) {
                rear.face(j * 4.11, y, .066, 1.89, 3.61, pane);
            }
    }
    for (double x : {-28., 24.})
        courtGlass(b, {x, 18.57, 17.56}, 22.56, 9.91, 2.04);
}
void crillon(Builder& b) {
    gabriel(b, false);
}
void hotelMarine(Builder& b) {
    gabriel(b, true);
}

// The wings are independent for sight picking and route frustum culling.
// The bridge uses the Seine datum. The others stand on the local grade.
constexpr Sight paris[]{
    {"Louvre - Richelieu Wing", "Paris", {48.8617338, 2.3364708, 36.6}, 116., 42., 20.6, 0., richelieuWing},
    {"Louvre - Denon Wing", "Paris", {48.8601596, 2.3355714, 38.2}, 116., 39., 20.6, 0., denonWing},
    {"Louvre - Cour Carree", "Paris", {48.8603544, 2.3385523, 45.8}, 92., 90., 18.9, 0., courCarree},
    {"Louvre - Galerie du Bord de l'eau", "Paris", {48.8602940, 2.3335745, 35.3}, 251., 21., 19.7, 0., flore},
    {"Louvre - Aile de Marsan", "Paris", {48.8625778, 2.3350546, 33.7}, 234., 19., 26.1, 0., marsan},
    {"Arc de Triomphe du Carrousel", "Paris", {48.8617252, 2.3329056, 19.9}, 7., 13., 20.6, 0., carrousel},
    {"Carrousel - Pyramide Inversee",
     "Paris",
     {48.8614404, 2.3341097, 6.9},
     79.,
     31.,
     20.6,
     0.,
     carrouselGarden},
    {"Musee d'Orsay", "Paris", {48.8599188, 2.3265946, 35.8}, 101.7, 37.8, 24.12, 25., orsay},
    {"Pont des Arts", "Paris", {48.85844355, 2.3375662, 12.5}, 6.8, 88.2, 18.44, 30., pontDesArts, true},
    {"Institut de France", "Paris", {48.8572696, 2.3369764, 44.}, 66.9, 42., 18.4, 20., institut},
    {"Institut - Cour de la Mazarine",
     "Paris",
     {48.8564731, 2.3374870, 25.6},
     22.,
     60.,
     -15.1,
     27.,
     mazarine},
    {"Les Invalides - Dome", "Paris", {48.8550272, 2.3125410, 107.}, 139., 104., 4.34, 0., invalides},
    {"Hotel des Invalides", "Paris", {48.8564799, 2.3127086, 34.7}, 102., 76., 4.34, 0., hotelDesInvalides},
    {"Grand Palais", "Paris", {48.8661716, 2.3125302, 67.54}, 102., 121., 4.34, 0., grandPalais},
    {"Palais de la Decouverte", "Paris", {48.8662120, 2.3108701, 29.6}, 27., 76., -1.02, 0., palaisAntin},
    {"Petit Palais", "Paris", {48.8660242, 2.3149400, 39.}, 47., 66., 4.34, 0., petitPalais},
    {"Place de la Concorde", "Paris", {48.8654765, 2.3211312, 30.28}, 14., 74., 25.56, 0., concorde},
    {"Palais Bourbon", "Paris", {48.8621395, 2.3186899, 29.1}, 38., 24., 25.56, 0., palaisBourbon},
    {"Hotel de Crillon", "Paris", {48.8673729, 2.3216310, 30.1}, 47.6, 36.5, 25.56, 0., crillon},
    {"Hotel de la Marine", "Paris", {48.8669228, 2.3230616, 29.5}, 48.4, 36.5, 25.56, 0., hotelMarine},
};
} // namespace
// Basin geometry sits at the grade of each courtyard or square,
// several metres above the Seine. Clear just their river-mask pixels
// before the CPU shore mips and GPU pages are made, including edge tiles.
void fitParisCourts(VectorTile& tile) {
    constexpr int side = vectorGroundSide;
    if (tile.span <= 0. || std::abs(tile.origin.lat - 48.863) > .025 ||
        std::abs(tile.origin.lon - 2.329) > .035)
        return;
    const double scale = tile.span / side;
    auto pixel = [&](double m) { return std::clamp(int(std::floor(m / scale + side * .5)), 0, side); };
    auto offset = [&](Geo at) {
        return Vec3{(at.lon - tile.origin.lon) * rad * radius * std::cos(tile.origin.lat * rad), 0.,
                    (tile.origin.lat - at.lat) * rad * radius};
    };
    auto clear = [&](Vec3 center, double extent, auto contains) {
        if (tile.ground.size() != 4 * side * side)
            return;
        int x0 = pixel(center.x - extent), x1 = pixel(center.x + extent + scale);
        int z0 = pixel(center.z - extent), z1 = pixel(center.z + extent + scale);
        for (int j = z0; j < z1; j++)
            for (int i = x0; i < x1; i++) {
                size_t k = 4 * (side * j + i);
                if (!tile.ground[k + 1])
                    continue;
                double a = (i + .5 - side * .5) * scale - center.x,
                       d = (j + .5 - side * .5) * scale - center.z;
                if (contains(a, d)) {
                    tile.ground[k + 1] = 0;
                    tile.ground[k + 2] = 0;
                    if (!tile.channels.empty())
                        tile.channels[k / 4] = 0;
                }
            }
    };
    auto louvre = offset({48.861012, 2.335854, 0.});
    const double c = std::cos(20.6 * rad), s = std::sin(20.6 * rad);
    clear(louvre, 81., [&](double x, double z) {
        return std::max(std::abs(x * c + z * s), std::abs(z * c - x * s)) < 55.;
    });
    auto pool = [](double x, double z) { return x * x + z * z < 10.25 * 10.25; };
    clear(louvre + Vec3{210.5 * c + s, 0., 210.5 * s - c}, 16.,
          [](double x, double z) { return x * x + z * z < 256.; });
    clear(offset({48.8659928, 2.3215065, 0.}), 11., pool);
    clear(offset({48.8649570, 2.3207535, 0.}), 11., pool);
    // Keep the low hedges around the inverted pyramid free of automatic
    // tall trees so the view along the palace axis remains open.
    auto parterre = louvre + Vec3{-136.2 * c - .31 * s, 0., -136.2 * s + .31 * c};
    if (std::abs(parterre.x) > tile.span * .5 + 36. || std::abs(parterre.z) > tile.span * .5 + 36.)
        return;
    std::erase_if(tile.trees, [&](const VectorTree& tree) {
        return std::hypot(tree.center.x - parterre.x, tree.center.z - parterre.z) < 35.1;
    });
}
std::span<const Sight> parisLandmarks() {
    return paris;
}
} // namespace frog
