#include "lands_end.hpp"
#include "mesh_builder.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <string_view>

namespace frog::landsEnd {
namespace {
using namespace architecture;
constexpr Vec3 east{1, 0, 0}, south{0, 0, 1};
constexpr Vec3 houseSite{-7115, 0, 1620}, alongHouse{.419452, 0, .907777}, bathSite{-7100, 0, 1400};
constexpr double promenade = 17.93, stairWidth = 2.74;
constexpr Vec3 stairStart{12.80, 23.74, 22.84}, stairFoot{-2.09, promenade, 22.84};
constexpr Paint white{0xe8e4d9}, plaster{0xd7d3c7}, stone{0xaaa18d, weathered}, marine{0xb4aa94, weathered},
    salt{0xc9bdab, weathered}, concrete{0xbdb8aa, asphalt}, coping{0xd2cbba}, bronze{0x554e43, steel},
    dark{0x393936}, charcoal{0x484848, steel}, verdigris{0x648182, steel}, satin{0xa3a59f, steel},
    putty{0xbab8ad}, frame{0x716e67, steel}, shadow{0x665f54}, window{0x49646b, office},
    lit{0xffcf90, litOffice};

// One vertical face. Positive horizontal distances run to the viewer's right
// and positive depths project toward the viewer, even on oblique walls.
struct Wall {
    Builder& b;
    Vec3 base, right;
    Vec3 out() const { return cross(right, up); }
    Vec3 p(double x, double y, double d) const { return base + right * x + up * y + out() * d; }
    void face(double x, double y, double d, double width, double height, Paint paint) const {
        b.panel(p(x, y, d), right * (.5 * width), up * (.5 * height), paint);
    }
    void slab(double x, double y, double d, double width, double height, double depth, Paint paint) const {
        b.beam(p(x - .5 * width, y, d), p(x + .5 * width, y, d), depth, height, paint);
    }
    void louver(double x, double y, double w, double h, int rows) const {
        face(x, y, .016, w, h, charcoal);
        for (int j = 0; j < rows; ++j)
            face(x, y + h * ((j + .5) / rows - .5), .037, w * .97, h * .54 / rows, satin);
        for (int s : {-1, 1})
            slab(x + s * w * .5, y, .06, .073, h + .07, .15, putty);
    }
};

// The original channel letters stand free above the roof. A chain of
// straight strokes also serves the smaller, flush signs on the camera.
std::string_view glyph(char c) {
    switch (c) {
    case 'A':
        return "004980 2262";
    case 'B':
        return "00095978665505 5574826000";
    case 'C':
        return "7869190702106081";
    case 'E':
        return "79090070 0565";
    case 'F':
        return "000979 0565";
    case 'G':
        return "78692907022060828444";
    case 'H':
        return "0009 0585 8089";
    case 'I':
        return "4049";
    case 'L':
        return "090070";
    case 'M':
        return "0009448980";
    case 'N':
        return "00098089";
    case 'O':
        return "206082876929070220";
    case 'R':
        return "00096987866404 4480";
    case 'S':
        return "7869190706557482602001";
    case 'T':
        return "0989 4940";
    case 'U':
        return "090220608289";
    default:
        return {};
    }
}
void letters(const Wall& wall, std::string_view text, Vec3 center, double size, double thickness, Paint paint,
             double depth = 0) {
    auto advance = [&](char c) { return size * (c == ' ' ? .58 : c == 'I' ? .42 : 1.); };
    double offset = 0;
    for (char c : text)
        offset -= advance(c) * .5;
    for (char c : text) {
        auto path = glyph(c);
        Vec3 previous{};
        bool pen = false;
        while (!path.empty()) {
            if (path.front() == ' ') {
                pen = false;
                path.remove_prefix(1);
                continue;
            }
            Vec3 next = center + wall.right * (offset + advance(c) * .5 + (path[0] - '4') * size * .082) +
                        up * ((path[1] - '0' - 4.5) * size * .093);
            path.remove_prefix(2);
            if (pen) {
                auto axis = unit(next - previous);
                auto radius = thickness * .5;
                Vec3 v = unit(cross(wall.out(), axis)) * radius;
                Vec3 a = previous - axis * radius, b = next + axis * radius;
                auto& mesh = wall.b;
                mesh.quad(a - v, b - v, b + v, a + v, paint);
                if (depth > 0) {
                    Vec3 back = wall.out() * (-depth);
                    mesh.quad(a + v + back, b + v + back, b - v + back, a - v + back, paint);
                    mesh.quad(a + v, b + v, b + v + back, a + v + back, paint);
                    mesh.quad(a - v + back, b - v + back, b - v, a - v, paint);
                    mesh.quad(a - v, a + v, a + v + back, a - v + back, paint);
                    mesh.quad(b - v + back, b + v + back, b + v, b - v, paint);
                }
            }
            previous = next;
            pen = true;
        }
        offset += advance(c);
    }
}

void rails(Builder& b, Vec3 a, Vec3 c, Paint paint, double spacing = 1.54) {
    int spans = std::max(1, int(std::ceil(length(c - a) / spacing)));
    for (int i = 0; i <= spans; ++i) {
        Vec3 p = a + (c - a) * (double(i) / spans);
        b.beam(p, p + up * 1.08, .064, .064, paint);
    }
    for (double h : {.24, .64, 1.08})
        b.tube(a + up * h, c + up * h, h > 1 ? .047 : .026, paint, 6);
}

// A curtain wall sits behind its structural frame. Keep each actual sheet
// of glass independent so room lighting and blinds align with the mullions.
void glassWall(const Wall& w, double width, double lo, double hi, int bays, int rows, Paint trim) {
    const double h = hi - lo, step = width / bays;
    for (int i = 0; i < bays; ++i) {
        double u = (i + .5) * step - width * .5;
        for (int j = 0; j < rows; ++j)
            w.face(u, lo + (j + .5) * h / rows, .026, step, h / rows, (i * 5 + j) % 7 == 3 ? window : lit);
    }
    for (int i = 0; i <= bays; ++i)
        w.slab(i * step - width * .5, (lo + hi) * .5, .09, .084, h, .17, trim);
    for (int j = 0; j <= rows; ++j)
        w.slab(0, lo + h * j / rows, .10, width, .082, .12, trim);
}

// The 1909 block is one storey on Point Lobos Avenue and three on
// the ocean. The last bays on the south return are blind recesses.
enum class Side { beach, ocean, street };
void classicalFront(const Wall& wall, Side side) {
    const int bays = side == Side::beach ? 9 : 11;
    const double width = side == Side::beach ? 21.7 : 26.2;
    const double step = width / bays;
    const bool street = side == Side::street;
    for (int level = street ? 2 : 0; level < 3; ++level) {
        double lo = level == 0 ? promenade : level == 1 ? 21.44 : 25.72;
        double hi = level == 0 ? 21.44 : level == 1 ? 25.72 : 31.16;
        double h = hi - lo;
        for (int k = 0; k < bays; ++k) {
            double x = (k - (bays - 1) * .5) * step;
            bool door = street && (k == 4 || k == 5 || k == 6);
            bool open = side == Side::ocean || (side == Side::beach && k < (level == 2   ? 6
                                                                            : level == 1 ? 5
                                                                                         : 4));
            double sill = lo + (door ? .08 : level == 2 ? .93 : level == 1 ? .71 : .8);
            double lintel = hi - (level == 2 ? 1.41 : .68);
            double span = step - .76;
            wall.face(x, (lo + hi) * .5, .012, step - .18, h - .22, {0xcfcbbf});
            wall.slab(x, hi - .43, .111, step - .42, .145, .23, plaster);
            if (open || door) {
                double middle = (sill + lintel) * .5;
                wall.face(x, middle, .031, span + .13, lintel - sill + .17, shadow);
                if (level > 0) {
                    double split = door ? lintel - .65 : middle + .17;
                    wall.face(x, (split + lintel) * .5, .054, span, lintel - split, window);
                    wall.face(x, (split + sill) * .5, .054, span, split - sill,
                              (k + level) % 5 == 1 ? window : lit);
                    wall.slab(x, split, .078, span, .066, .095, frame);
                } else {
                    wall.face(x, middle, .051, span, lintel - sill, window);
                }
                for (int s : {-1, 1}) {
                    wall.slab(x + s * (span + .12) * .5, middle, .081, .085, lintel - sill + .18, .095,
                              putty);
                    if (door) {
                        wall.slab(x + s * .058, middle, .154, .041, .84, .14, bronze);
                        wall.slab(x + (s * .5) * span, sill + .06, .115, .095, .12, .16, bronze);
                    }
                }
                wall.slab(x, lintel + .10, .095, span + .22, .09, .21, plaster);
                wall.slab(x, sill - .06, .135, span + .23, .12, .30, white);
                if (door)
                    wall.slab(x, middle, .104, .067, lintel - sill, .09, frame);
            } else {
                wall.face(x, (lo + hi) * .5, .039, step - .56, h - 1.15, plaster);
                if (street) {
                    wall.slab(x, lo + 2.6, .145, step - .53, .083, .18, white);
                    wall.slab(x, lo + 2.35, .267, .39, .14, .28, putty);
                    wall.b.box(wall.p(x, lo + 2.268, .285), .249, .057, .294, lampLight);
                }
            }
        }
        for (int i = 0; i <= bays; ++i) {
            double x = step * (i - bays * .5);
            wall.slab(x, (lo + hi) * .5, .135, .435, h, .32, white);
            wall.slab(x, hi - .275, .183, .592, .147, .39, plaster);
            wall.slab(x, lo + .175, .17, .57, .29, .34, plaster);
        }
        wall.slab(0, hi - .206, .204, width + .60, .197, .423, white);
        wall.slab(0, hi - .036, .19, width + .50, .146, .441, putty);
        wall.slab(0, hi + .055, .255, width + .68, .129, .58, white);
        if (level == 2) {
            wall.slab(0, hi + .342, .143, width + .53, .476, .347, plaster);
            wall.slab(0, hi + .57, .187, width + .64, .097, .48, white);
            wall.slab(0, hi + .636, .177, width + .63, .059, .488, frame);
            for (int i = 0; i < 7 * bays; ++i)
                wall.slab((i + .5) * step / 7. - width * .5, hi - .158, .44, .128, .123, .095, white);
        }
    }
}

void fanPalm(Builder& b, Vec3 p, double height) {
    b.tube(p, p + up * .61, .43, bronze, 12, true);
    b.tube(p + up * .52, p + up * .62, .472, frame, 12);
    Vec3 crown = p + up * height;
    b.tube(p + up * .60, crown, .122, {0x82644a}, 8);
    b.tube(crown - up * .36, crown, .199, {0x634a34}, 8);
    // Fold each fan at the centre rib rather than using a crossed billboard.
    for (int i = 0; i < 25; ++i) {
        double a = 2.39996 * i, t = i / 24.;
        Vec3 dir = ring(a), side = cross(dir, up) * (.17 - .067 * t);
        Vec3 root = crown - up * (.21 * t), knee = root + dir * .33 + up * (.53 - .61 * t);
        Vec3 tip = knee + dir * (.35 + .29 * t) + up * (.24 - .85 * t);
        Paint paint{t > .84 ? 0x807139u : (i % 2 ? 0x4d6533u : 0x647b3fu)};
        for (int s : {-1, 1}) {
            Vec3 fold = knee + side * s - up * .092;
            b.triangle(root, fold, knee, paint);
            b.triangle(knee, fold, tip, paint);
            b.triangle(knee, fold, root, paint);
            b.triangle(tip, fold, knee, paint);
        }
    }
}

void diningRoom(Builder& b) {
    b.box({1.05, 24.02, -.45}, 21.70, 14.37, 26.20, plaster);
    classicalFront({b, {1.05, 0, 12.65}, east}, Side::beach);
    classicalFront({b, {-9.80, 0, -.45}, south}, Side::ocean);
    Wall front{b, {11.90, 0, -.45}, south * -1};
    classicalFront(front, Side::street);
    b.box({1.05, 31.25, -.45}, 21.61, .14, 26.11, {0xbebcaf, asphalt});
    b.box({1.05, 31.47, -13.55}, 21.75, .58, .31, white);
    for (double x : {-9.70, 11.79})
        b.box({x, 31.49, -.45}, .35, .615, 26.32, plaster);

    for (int i = -4; i <= 4; ++i) {
        Vec3 foot = front.p(i * 1.42, 31.31, -1.56);
        Vec3 head = front.p(i * 1.42, 32.89, -.24);
        b.beam(foot, head, .068, .068, frame);
        b.beam(head, head - up * 1.17, .084, .085, frame);
    }
    front.slab(0, 31.925, -.223, 12.16, .069, .127, charcoal);
    front.slab(0, 32.821, -.223, 12.16, .068, .12, charcoal);
    letters(front, "CLIFF HOUSE", front.p(0, 32.58, -.016), 1.22, .197, white, .145);

    for (int i = 0; i < 7; ++i) {
        const double z = 1.83 + i * 1.43;
        b.box({8.14, 31.37, z}, 5.04, .128, 1.336, {0x686b6b, asphalt});
        for (int k = 0; k < 3; ++k)
            b.box({6.47 + k * 1.674, 31.46, z}, 1.592, .086, 1.235, {0x414f55, glass});
    }
    for (int i = 0; i < 4; ++i) {
        Vec3 vent{6.0 + 3.1 * std::cos(i * 1.73), 31.29, -4.2 + 2.7 * std::sin(i * 1.73)};
        b.tube(vent, vent + up * .39, .185, satin, 8);
        b.tube(vent + up * .35, vent + up * .44, .26, zinc, 8, true);
    }
    // Shallow fall across the entrance apron to meet the road tile.
    for (int i = 0; i < 12; ++i) {
        double z = -13.57 + i * 2.197;
        double y = 26.04 - .39 * smooth(-8., 12., z);
        for (int j = 0; j < 5; ++j) {
            double h = y - .013 * j;
            b.box({13.273 + j * 2.176, h - .515, z + 1.095}, 2.168, 1.03, 2.184,
                  (i + j) % 3 ? concrete : Paint{0xbebcaf, asphalt});
        }
        b.box({23.125, y - .115, z + 1.098}, .241, .18, 2.192, putty);
    }
    for (int i : {-4, -3, -2, 2, 3, 4}) {
        double z = -.45 + i * 2.383;
        fanPalm(b, {13.37, 25.997 - .39 * smooth(-8., 12., z), z}, 2.65 + .21 * std::sin(i * 7.));
    }
}

void pavilion(Builder& b) {
    // The Sutro wing has a barrel roof spanning north/south. The centre
    // glazing is proud of the standing seam skin and the end walls.
    constexpr double left = -7.64, right = 7.82, axis = -28.45;
    b.box({.09, 23.23, axis}, right - left, 13.58, 15.8, plaster);
    auto vault = [](double x, int i) {
        double t = (i - 8.) / 8.;
        return Vec3{x, 30.056 + 2.1 * (1. - t * t), axis + 7.92 * t};
    };
    for (int j = 0; j < 16; ++j) {
        Vec3 a = vault(left, j), c = vault(right, j), d = vault(right, j + 1), e = vault(left, j + 1);
        b.quad(a, e, d, c, j % 3 == 0 ? Paint{0x607372, steel} : Paint{0x5d6e6e, steel});
        b.quad({left, 29.88, e.z}, e, a, {left, 29.88, a.z}, concrete);
        b.quad({right, 29.88, c.z}, c, d, {right, 29.88, d.z}, concrete);
        for (int i = 0; i <= 24; ++i) {
            double x = std::lerp(left, right, i / 24.);
            b.beam(vault(x, j), vault(x, j + 1), .059, .124, verdigris);
        }
    }
    b.box({0, 32.13, axis}, 9.34, .36, 1.74, frame);
    for (int i = -3; i <= 3; ++i)
        b.box({1.298 * i, 32.348, axis}, 1.20, .09, 1.59, {0x425359, glass});
    for (double z : {axis - 7.9, axis + 7.9})
        b.box({.09, 29.92, z}, 15.75, .33, .31, white);

    for (int j = 0; j < 2; ++j) {
        double y = j == 0 ? 21.24 : 25.57;
        glassWall({b, {left, 0, axis}, south}, 15.31, y, y + 3.82, 7, 4, zinc);
        glassWall({b, {-2.14, 0, -36.35}, east * -1}, 10.49, y, y + 3.82, 5, 4, zinc);
    }
    b.box({left - .103, 25.31, axis}, 1.03, .409, 15.94, white);
    b.box({-2.14, 25.31, -36.44}, 11.89, .424, .92, white);
    Wall north{b, {-2.14, 0, -36.35}, east * -1};
    Wall west{b, {left, 0, axis}, south};
    for (int j = -2; j <= 2; ++j)
        north.louver(j * 1.96, 19.54, 1.53, 1.78, 11);
    for (int j = -3; j <= 3; ++j)
        west.louver(j * 2.12, 19.52, 1.55, 1.65, 11);
    for (double x : {left, 3.27, right})
        b.box({x, 23.9, -36.37}, .39, 12.23, .442, plaster);

    // Visitor overlook and bridge off Point Lobos Avenue.
    b.box({7.194, 21.03, -41.853}, 8.11, 9.52, 11.14, plaster);
    b.box({7.19, 25.8, -41.85}, 8.24, .18, 11.21, concrete);
    Wall returnWall{b, {3.139, 0, -41.853}, south};
    glassWall({b, {3.139, 0, -38.749}, south}, 3.88, 21.33, 24.95, 2, 2, frame);
    for (int i = 0; i < 3; ++i)
        returnWall.face(-4.24 + 1.861 * i, 24.41, .014, 1.52, .34, window);
    returnWall.face(-3.13, 20.43, .024, 2.01, 4.2, frame);
    returnWall.slab(-3.13, 20.4, .1, .075, 4.3, .13, putty);
    b.box({3.125, 26.365, -41.85}, .372, 1.17, 11.52, white);
    b.box({7.192, 26.365, -47.4}, 8.47, 1.17, .35, white);
    b.box({13.43, 25.342, -40.63}, 4.65, .91, 6.5, concrete);
    b.box({13.46, 26.273, -43.82}, 4.72, 1.068, .321, white);
    b.box({13.46, 26.273, -37.47}, 4.72, 1.068, .321, white);
    for (int j = 0; j < 2; ++j)
        north.louver(-7.02 - j * 2., 28.312, 1.4, 1.042, 8);

    // Street-facing entrance and sloping glazed link back to the dining room.
    b.box({.28, 23.379, -17.05}, 13.94, 13.44, 7.06, putty);
    b.box({-.19, 29.96, -17.05}, 14.01, .25, 7.08, white);
    b.box({-5.98, 32.21, -17.96}, 3.03, 4.96, 3.19, {0x80a3a3, steel});
    b.box({-5.98, 34.74, -17.96}, 3.19, .154, 3.31, satin);
    for (int s : {-1, 1}) {
        b.box({-5.98 + s * 1.493, 32.21, -17.96}, .155, 5.01, 3.216, verdigris);
        Wall shaft{b, {-5.98, 0, -17.96 + s * 1.601}, east * s};
        shaft.louver(0, 33.637, 2.467, 1.47, 14);
    }
    for (int j = 0; j < 2; ++j)
        glassWall({b, {-6.69, 0, -17.05}, south}, 6.47, 21.45 + j * 4.08, 25.33 + j * 4.08, 3, 2, satin);
    glassWall({b, {7.25, 0, -17.05}, south * -1}, 6.96, 25.75, 29.82, 4, 2, frame);
    b.box({9.797, 25.396, -16.91}, 5.12, .842, 7.19, concrete);
    for (int i = 0; i < 6; ++i) {
        double z = -20.45 + i * 1.146;
        Vec3 a{7.24, 30.047, z}, c{12., 29.104, z};
        b.quad(a, a + south * 1.138, c + south * 1.138, c, {0x4f686c, glass});
        b.beam(a, c, .09, .144, satin);
    }
    b.box({11.969, 29.083, -17.04}, .172, .24, 7., satin);
    for (double z : {-20.47, -13.64})
        b.tube({11.95, 25.76, z}, {11.95, 29.05, z}, .087, satin, 8);
    b.box({9.73, 26.521, axis}, 3.8, 5.39, 15.34, plaster);
    Wall eastSide{b, {11.63, 0, axis}, south * -1};
    for (int i = -2; i <= 2; ++i)
        eastSide.face(i * 2.51, 27.12, .031, 1.52, 1.03, window);
    eastSide.slab(0, 29.15, .071, 15.38, .289, .25, white);
}

void steps(Builder& b, Vec3 top, Vec3 foot, double width, int n) {
    Vec3 along{foot.x - top.x, 0, foot.z - top.z};
    Vec3 edge = unit(cross(up, along)) * (width * .45);
    for (int i = 0; i < n; ++i) {
        Vec3 a = top + (foot - top) * (double(i) / n);
        Vec3 c = a + along * (1. / n);
        b.beam(a - up * .61, c - up * .61, width, 1.22, concrete);
        b.beam(c - up * .029, c - up * .029 + along * (.06 / n), width, .057, white);
    }
    for (int side : {-1, 1})
        rails(b, top + edge * side, foot + edge * side, frame);
}

void oceanBalcony(Builder& b) {
    // The curved western projection is an open deck over the lower level.
    auto side = [](int i) {
        double t = i / 12.;
        return Vec3{-16.93 + 5.52 * (1. - t) * (1. - t), 21.325, -19.8 + 27.26 * t};
    };
    for (int i = 0; i < 12; ++i) {
        Vec3 a = side(i), c = side(i + 1);
        b.quad(a, c, {-9.7, c.y, c.z}, {-9.7, a.y, a.z}, concrete);
        b.quad(a - up * .36, {-9.7, a.y - .36, a.z}, {-9.7, c.y - .36, c.z}, c - up * .36, shadow);
        b.beam(a - up * .21, c - up * .21, .29, .47, white);
        rails(b, a, c, zinc, 2.61);
        if (i % 2 == 1)
            b.box(c + Vec3{.59, -2.114, 0}, .58, 4.0, .56, plaster);
    }
    for (int j : {0, 12}) {
        Vec3 a = side(j), c{-9.73, a.y, a.z};
        b.beam(a - up * .18, c - up * .18, .269, .425, white);
        rails(b, a, c, zinc);
    }
    b.box({-9.144, 19.373, -16.716}, 5.008, 4.056, 6.62, plaster);
    b.box({-9.424, 21.26, -16.716}, 5.068, .235, 6.62, concrete);
}

struct Section {
    double z, left, right;
    // Exposed depth of masonry below the promenade before it meets the rock.
    double toe{};
};
// Sections measured across the 17.6 m lower terrace. A small allowance
// keeps the paved surface above the six-metre terrain filter.
constexpr Section deck[] = {
    {-52.02, 5.27, 10.0, 15.4},    {-48.7, -1.64, 9.7, 14.6},      {-41.1, -11.26, 6.55, 13.38},
    {-36.5, -15.91, 4.62, 12.51},  {-33.2, -15.67, -7.44, 12.1},   {-23.1, -15.02, -7.44, 12.87},
    {-19.7, -17.99, -7.41, 13.02}, {-16.91, -20.17, -9.65, 12.85}, {-13.39, -21.93, -9.63, 13.49},
    {-9.7, -27.57, -9.68, 13.05},  {-5.24, -34.03, -9.68, 12.74},  {-2.45, -34.86, -9.68, 12.14},
    {6.72, -33.03, -9.68, 12.72},  {10.37, -31.77, -9.68, 13.17},  {12.34, -29.36, -9.68, 13.03},
    {13.13, -26.46, -4.37, 13.14}, {15.49, -15.74, -3.23, 12.23},  {19.49, -10.73, -2.71, 11.37},
    {22.58, -9.76, -1.62, 10.89},  {30.62, -1.91, 2.34, 11.62},    {37.81, .77, 5.93, 11.63},
    {42.77, .83, 6.32, 10.95},     {46.51, .63, 6.05, 11.17},      {49.84, .03, 5.80, 11.78},
    {54.91, -.33, 5.06, 13.81},    {61.84, 1.49, 5.66, 14.71},     {66.26, 4.26, 7.68, 12.11},
    {73.63, 9.02, 12.31, 12.54},   {80.03, 13.93, 17.22, 13.07},   {84.04, 16.82, 20.45, 13.52},
};
struct Detail {
    uint32_t state;
    double draw() {
        state = state * 1664525u + 1013904223u;
        return double(state >> 8) / 16777216.;
    }
    double range(double lo, double hi) { return std::lerp(lo, hi, draw()); }
};

void fragment(Builder& b, Detail& d, Vec3 p, double size, Paint paint) {
    // Broken edges are low-poly pieces with a tilted crown and a wider foot.
    double a = d.range(.07, 1.33), h = d.range(.46, .92) * size;
    Vec3 summit = p + ring(a, .12 * size) + up * h;
    auto points = [&](int k) {
        Vec3 dir = ring(a + pi * k / 3, size * d.range(.64, 1.21));
        return std::array<Vec3, 2>{p + dir - up * (.88 * size), p + dir * .77 + up * (h * d.range(.29, .77))};
    };
    auto first = points(0), s = first;
    for (int i = 1; i <= 6; ++i) {
        auto t = i == 6 ? first : points(i);
        b.quad(s[0], t[0], t[1], s[1], paint);
        b.triangle(s[1], t[1], summit, paint);
        s = t;
    }
}

void reeds(Builder& b, Detail& d, Vec3 p, double size) {
    constexpr Paint colours[] = {{0x656136}, {0x777041}, {0x676c38}, {0x838052}, {0x99915f}};
    for (int i = 0; i < 8; ++i) {
        double a = i * 2.39996;
        Vec3 dir = ring(a), w = cross(up, dir) * (.097 * size);
        Vec3 root = p + dir * (.06 * size) - up * (.07 * size);
        Vec3 tip = p + dir * (size * d.range(.27, .92)) + up * (size * d.range(.28, 1.24));
        Paint tint = colours[int(d.draw() * 5)];
        b.triangle(root - w, root + w, tip, tint);
        b.triangle(root + w, root - w, tip, tint);
    }
}

void terraces(Builder& b) {
    Detail dither{1909};
    for (size_t i = 1; i < std::size(deck); ++i) {
        auto q = deck[i - 1], r = deck[i];
        Vec3 a{q.left, promenade, q.z}, c{r.left, promenade, r.z};
        Vec3 d{r.right, promenade, r.z}, e{q.right, promenade, q.z};
        b.quad(a, c, d, e, concrete);
        b.quad(e, d, d - up * 3., e - up * 3., stone);
        Vec3 f{a.x, q.toe, a.z}, g{c.x, r.toe, c.z};
        b.quad(a, f, g, c, marine);
        b.quad(f, f - up * 8.5, g - up * 8.5, g, {0x7d705e, weathered});
        // Weathered sandstone under the parapet. Hide the flat cut of the
        // DEM with a buttress that tapers into the natural cliff.
        int outcrops = std::max(1, int(length(c - a) * 1.23));
        for (int k = 0; k < outcrops; ++k) {
            Vec3 toe = f + (g - f) * ((k + dither.draw()) / outcrops);
            Vec3 out = unit(cross(c - a, up));
            double depth = dither.range(.47, 2.15);
            double rockSize = dither.range(.86, 1.72);
            Paint rock{k % 3 == 1 ? 0x7b6954u : 0x85745fu, weathered};
            fragment(b, dither, toe + out * .47 - up * depth, rockSize, rock);
            fragment(b, dither, toe + out * 1.25 - up * (depth + 2.), 1.83, rock);
            if (k % 4 == 0)
                reeds(b, dither, toe + out * .38 - up * (depth - rockSize * .53), .403);
        }
        // Panel rhythm and seams are independent of the bends in the path.
        int count = std::max(1, int(std::round(length(c - a) / 3.42)));
        for (int j = 0; j < count; ++j) {
            Vec3 p = a + (c - a) * (double(j) / count), end = p + (c - a) * (1. / count);
            b.beam(p + up * .54, end + up * .54, .32, 1.12, i < 11 ? salt : plaster);
            b.beam(p + up * 1.11, end + up * 1.11, .426, .106, coping);
            b.box(p + up * .56, .443, 1.177, .442, putty);
            b.beam(p - up * .135, end - up * .135, .46, .322, i < 11 ? concrete : coping);
        }
        if (q.z > 14. && q.z < 73.) {
            b.beam(e + up * .34, d + up * .34, .36, .723, stone);
            b.beam(e + up * .716, d + up * .716, .407, .077, concrete);
        }
        double depth = length(c - a);
        int joints = std::max(1, int(std::round(depth / 3.06)));
        for (int k = 0; k < joints; ++k) {
            double t = (k + .5) / joints;
            b.beam(a + (c - a) * t, e + (d - e) * t, .013, .007, {0x958e7c});
        }
    }
    b.box({7.632, 17.39, -52.037}, 4.91, 3.37, .413, concrete);
    b.box({-1.34, 18.734, 14.23}, 6.65, 3.18, 3.21, concrete);
    b.box({6.819, 19.22, 16.967}, 9.544, 5.497, 8.37, plaster);
    b.box({6.819, 22.03, 16.967}, 9.62, .164, 8.438, concrete);
    b.box({2.15, 22.445, 16.946}, .286, .856, 8.334, white);
    b.box({6.819, 22.44, 21.092}, 9.61, .93, .297, white);
    // Stair down the south face to the seawall promenade.
    steps(b, stairStart, stairFoot, stairWidth, 33);
    b.box({13.17, 22.499, 22.84}, .756, 2.437, 2.672, concrete);
    b.box({-2.53, 17.282, 22.84}, 1.31, 1.283, 2.77, concrete);
}

void camera(Builder& b) {
    constexpr Paint butter{0xe8ddb0}, edge{0xd8cda0}, black{0x292a29}, blue{0x719eca, steel};
    constexpr double top = promenade + 2.839, mid = promenade + 1.407, front = 2.67;
    b.box({0, mid, 0}, 5.34, 2.876, 5.25, butter);
    for (int s : {-1, 1}) {
        b.box({0, mid, 2.978 * s}, 5.33, 1.85, .764, butter);
        b.taper({0, promenade, 2.774 * s}, {0, promenade + .496, 2.977 * s}, 5.32, .346, 5.33, .765, edge);
        b.taper({0, promenade + 2.32, 2.977 * s}, {0, top, 2.774 * s}, 5.33, .766, 5.32, .346, butter);
        b.box({0, mid, 3.355 * s}, 5.37, .306, .043, black);
        b.box({0, mid, 3.382 * s}, 5.384, .185, .025, blue);
        b.box({0, promenade + .044, s * 2.758}, 5.36, .115, .366, bronze);
        b.box({front + .011, mid, s * 2.375}, .034, .307, 1.949, black);
        b.box({front + .038, mid, s * 2.375}, .032, .177, 1.956, blue);
        Vec3 center{front, mid, 2.109 * s};
        b.tube(center, center + east * .219, .562, black, 24, true);
        b.tube(center + east * .218, center + east * .256, .49, {0x222424}, 24, true);
        for (int i = 0; i < 24; ++i) {
            double a = 2 * pi * i / 24;
            Vec3 start = center + Vec3{0, .56 * std::cos(a), .56 * std::sin(a)};
            b.beam(start, start + east * .189, .047, .057, charcoal);
        }
    }
    b.box({0, top + .02, 0}, 5.34, .062, 5.37, putty);
    b.box({0, top + .054, 0}, 5.23, .038, 5.25, concrete);
    // Circular lens housing, belt and conical rotating hood.
    Vec3 foot{0, top, 0};
    b.tube(foot, foot + up * 1.344, .861, butter, 28, true);
    b.tube(foot + up * .27, foot + up * .559, 1.09, blue, 28, true);
    b.tube(foot + up * 1.309, foot + up * 1.367, .903, white, 28, true);
    for (int i = 0; i < 24; ++i) {
        Vec3 a = foot + ring(i * pi / 12, .86), c = foot + ring((i + 1) * pi / 12, .86);
        b.triangle(a + up * 1.35, c + up * 1.35, foot + up * 2.16, i % 2 ? charcoal : frame);
        b.tube(a + up * .55, a + up * 1.35, .011, edge, 4);
    }
    b.box({.552, top + 1.573, 0}, .35, .391, .529, black);
    b.box({.738, top + 1.568, 0}, .041, .315, .422, {0x3f545f, glass});
    Wall sign{b, {front, 0, 0}, south * -1};
    sign.slab(0, promenade + 1.216, .081, 2.491, 2.52, .19, edge);
    sign.face(0, promenade + 1.192, .185, 2.263, 2.29, blue);
    sign.face(0, promenade + 1.181, .191, 2.096, 2.19, dark);
    sign.face(-.605, promenade + 1.643, .201, .791, 1.054, {0x536476, glass});
    sign.face(-.605, promenade + .604, .206, .816, .959, blue);
    for (int k = 0; k < 9; ++k)
        sign.face(-.934 + k * .082, promenade + .604, .214, .018, .952, {0x94b8d5});
    sign.face(-.46, promenade + 1.159, .214, .207, .064, white);
    sign.slab(-.605, promenade + 1.135, .332, .939, .086, .277, edge);
    sign.face(.42, promenade + 1.116, .21, 1.122, 2.167, {0x68859d});
    sign.face(.423, promenade + .841, .219, 1.018, 1.382, {0x7796b1});
    for (int i : {-1, 1}) {
        Vec3 corner = sign.p(i * 1.08, promenade, .272);
        Vec3 dir = unit(sign.right * (i * .27) + sign.out() * .9);
        Wall door{b, corner + dir * .449, dir * i};
        door.slab(0, 1.183, .006, .957, 2.329, .092, butter);
        door.face(0, 1.183, .067, .809, 2.181, bronze);
        door.face(0, 1.183, .079, .764, 2.124, butter);
        if (i == 1) {
            door.face(0, 1.519, .096, .514, .773, white);
            door.face(0, 1.752, .108, .472, .226, blue);
            for (int k = 0; k < 4; ++k)
                door.face(0, 1.559 - k * .074, .118, .403, .027, frame);
        }
    }
    sign.slab(0, promenade + 2.799, .169, 2.638, .952, .17, edge);
    sign.face(0, promenade + 2.804, .271, 2.442, .812, black);
    letters(sign, "CAMERA OBSCURA", sign.p(0, promenade + 2.914, .302), .161, .021, white);
    Wall side{b, {0, 0, 3.418}, east};
    letters(side, "GIANT CAMERA", side.p(-.249, promenade + 2.018, .041), .338, .059, black);
    side.face(2.036, promenade + 1.267, .017, .674, 1.972, putty);
    side.face(2.036, promenade + 1.274, .023, .588, 1.869, edge);
    side.slab(1.842, promenade + 1.138, .045, .123, .054, .081, bronze);
}

// Both mills have projecting galleries. Murphy's has an octagonal masonry
// base and a slate-clad frame. The north mill is round with timber shingles.
struct Mill {
    double base, gallery, shoulder, hub;
    double baseRadius, skirt, neck, deckRadius, arm, rake, angle;
    bool murphy;
};
constexpr Mill dutch{8.94, 17.12, 30.95, 32.62, 5.12, 4.43, 3.07, 9.07, 15.545, .157, .72, false};
constexpr Mill murphy{7.27, 15.58, 31.12, 33.11, 5.746, 4.853, 3.529, 11.45, 17.37, .149, .528, true};
constexpr Paint darkOak{0x514334}, cedar{0x845437}, slateGrey{0x565b64}, ridge{0x929997, steel};

void loft(Builder& b, double bottom, double top, double r0, double r1, int sides, Paint paint,
          bool cover = false, double phase = 0.) {
    for (int i = 0; i < sides; ++i) {
        Vec3 s = ring(phase + 2 * pi * i / sides), t = ring(phase + 2 * pi * (i + 1) / sides);
        Vec3 a = s * r0 + up * bottom, d = t * r0 + up * bottom, c = t * r1 + up * top, e = s * r1 + up * top;
        b.quad(a, d, c, e, paint);
        if (cover)
            b.triangle(up * top, e, c, paint);
    }
}
void gallery(Builder& b, Mill m) {
    int count = m.murphy ? 8 : 24;
    double phase = pi / count;
    Paint base = m.murphy ? Paint{0x9a725f, ashlar} : Paint{0x887968, ashlar};
    double r = m.baseRadius, half = pi / count;
    loft(b, m.base - 2.31, m.gallery - .39, r, r - .055, count, base, false, phase);
    loft(b, m.gallery - .57, m.gallery - .37, r + .119, r + .119, count, m.murphy ? cedar : darkOak, false,
         phase);
    loft(b, m.gallery - .37, m.gallery - .31, r + .165, r + .125, count, shadow, true, phase);
    loft(b, m.base - .973, m.base + .279, r + .12, r + .12, count, shadow, false, phase);
    for (int k = 0; k < 8; ++k) {
        Vec3 direction = ring(k * pi / 4.), right = cross(up, direction);
        Wall wall{b, direction * ((r - .038) * std::cos(half)), right};
        if (k % 4 == 0) {
            wall.slab(0, m.base + 1.15, .01, 1.66, 2.53, .235, putty);
            wall.face(0, m.base + 1.098, .141, 1.403, 2.30, shadow);
            wall.face(0, m.base + 1.085, .152, 1.22, 2.23, m.murphy ? white : darkOak);
            wall.slab(0, m.base + 2.441, .116, 1.808, .238, .364, plaster);
            wall.slab(0, m.base + 1.07, .19, .032, 2.12, .042, frame);
            wall.slab(0, m.base - .046, .46, 1.893, .274, .915, stone);
            wall.slab(0, m.base - .23, .688, 2.023, .183, 1.15, concrete);
        } else if (k % 2 == 1) {
            wall.slab(0, m.base + 1.756, .034, .72, 1.409, .185, shadow);
            wall.face(0, m.base + 1.761, .143, .592, 1.274, window);
            wall.slab(0, m.base + 2.45, .117, .851, .12, .222, putty);
        }
        wall.face(0, m.gallery - 2.174, .057, .736, 1.176, shadow);
        wall.face(0, m.gallery - 2.178, .086, .585, 1.059, window);
        wall.slab(0, m.gallery - 2.114, .143, .71, .067, .19, bronze);
    }

    int sectors = m.murphy ? 8 : 16;
    Vec3 centre = up * m.gallery;
    Paint timber = m.murphy ? Paint{0x795342} : darkOak;
    for (int k = 0; k < sectors; ++k) {
        Vec3 q = ring((k + .5) * 2 * pi / sectors), s = ring((k + 1.5) * 2 * pi / sectors);
        Vec3 a = centre + q * m.deckRadius, c = centre + s * m.deckRadius;
        Vec3 e = centre + q * (r - .45), d = centre + s * (r - .45);
        b.quad(e, a, c, d, {0x573b2c});
        Vec3 lift = up * .014;
        int boards = std::max(2, int((m.deckRadius - r) / .205));
        for (int i = 0; i < boards; ++i) {
            Vec3 u = e + lift + (a - e) * ((i + .03) / boards), v = d + lift + (c - d) * ((i + .03) / boards);
            Vec3 q0 = e + lift + (a - e) * ((i + .97) / boards),
                 q1 = d + lift + (c - d) * ((i + .97) / boards);
            b.quad(u, q0, q1, v, i % 3 == 0 ? Paint{0x725443, asphalt} : Paint{timber.rgb, asphalt});
        }
        b.quad(e - up * .19, d - up * .19, c - up * .19, a - up * .19, bronze);
        b.beam(a - up * .192, c - up * .192, .26, .38, timber);
        Vec3 p = centre + q * (r - .17);
        b.beam(p - up * .34, a - up * .34, .221, .301, timber);
        b.beam(p - up * 4.113, a - q * .37 - up * .32, .221, .251, timber);
        b.beam(p - up * 2.221, a - q * 1.824 - up * .28, .178, .21, darkOak);
        for (int i = 1; i < 4; ++i) {
            Vec3 v = q + (s - q) * (.25 * i);
            b.beam(centre + v * (r - .54) - up * .251, centre + v * m.deckRadius - up * .251, .144, .26,
                   darkOak);
        }
        // The gallery rail turns at each post, as on the two real mills.
        int posts = m.murphy ? 5 : 3;
        for (int i = 0; i < posts; ++i) {
            Vec3 foot = a + (c - a) * (double(i) / posts);
            b.beam(foot, foot + up * 1.048, .097, .106, timber);
        }
        for (double h : {.29, .676, 1.031})
            b.beam(a + up * h, c + up * h, .096, h > .9 ? .098 : .064, timber);
    }
}

void tower(Builder& b, Mill m) {
    gallery(b, m);
    // Slight overlap and a narrow shadow at the bottom of each shingle
    // course. Put the windows on the actual tapered planes.
    int sides = m.murphy ? 8 : 20;
    double half = pi / sides;
    double rise = m.shoulder - m.gallery;
    constexpr int courses = 57;
    for (int k = 0; k < courses; ++k) {
        double lo = double(k) / courses, hi = double(k + 1) / courses;
        double r0 = std::lerp(m.skirt, m.neck, lo), r1 = std::lerp(m.skirt, m.neck, hi);
        for (int j = 0; j < sides; ++j) {
            Vec3 a = ring((2 * j + 1) * half), c = ring((2 * j + 3) * half);
            Vec3 u = up * (m.gallery + lo * rise), v = up * (m.gallery + hi * rise);
            constexpr Paint timber[] = {{0x605750}, {0x574e47}, {0x655b51}, {0x615649}, {0x675a4a}};
            constexpr Paint slateTiles[] = {slateGrey, {0x5b5d63}, {0x56565d}, {0x585963}, {0x55575b}};
            unsigned which = (k * 131 + j * 71 + k * j * 7u) % 5;
            auto color = m.murphy ? slateTiles[which] : timber[which];
            b.quad(u + a * (r0 + .02), u + c * (r0 + .02), v + c * r1, v + a * r1, {color.rgb, weathered});
            b.quad(u + a * r0, u + c * r0, u + c * (r0 + .02), u + a * (r0 + .02), dark);
        }
    }
    for (int k = 0; k < sides; ++k) {
        Vec3 v = ring((2 * k + 1) * half);
        if (m.murphy)
            b.beam(v * m.skirt + up * m.gallery, v * m.neck + up * m.shoulder, .098, .084, {0x696874});
        if (k % (m.murphy ? 2 : 5) != 0)
            continue;
        Vec3 out = ring(2 * k * half), tangent = cross(up, out);
        for (int j = 0; j < 3; ++j) {
            double height = m.gallery + 1.144 + j * 4.38;
            double r = std::lerp(m.skirt, m.neck, (height - m.gallery) / rise) * std::cos(half);
            Wall wall{b, out * r, tangent};
            Paint trim = m.murphy ? white : Paint{0x9c8a70};
            double w = j == 0 ? 1.12 : .678, h = j == 0 ? 2.37 : 1.17;
            wall.slab(0, height, .025, w, h, .337, trim);
            wall.face(0, height, .214, w - .152, h - .164, j == 0 ? darkOak : window);
            wall.slab(0, height + .5 * h, .115, w + .129, .115, .303, trim);
            wall.slab(0, height - .5 * h, .189, w + .097, .082, .318, trim);
            if (j) {
                wall.slab(0, height + .043, .237, w - .105, .046, .063, trim);
                wall.slab(0, height, .233, .035, h - .086, .077, trim);
            }
        }
    }
    Paint metal = m.murphy ? Paint{0x798f89, steel} : Paint{0x7f8173, steel};
    double join = m.shoulder, r = m.neck;
    loft(b, join - .09, join + .235, r + .149, r + .162, 24, charcoal, true);
    loft(b, join + .246, join + .562, r + .166, r + .452, 24, bronze);
    if (m.murphy) {
        loft(b, join + .542, join + 2.873, r + .422, r + .294, 24, metal);
        loft(b, join + 2.868, join + 4.19, r + .294, .203, 24, metal, true);
        for (int i = 0; i < 24; ++i) {
            Vec3 v = ring(i * pi / 12.);
            b.beam(up * (join + .55) + v * (r + .421), up * (join + 2.877) + v * (r + .286), .042, .048,
                   ridge);
            b.beam(up * (join + 2.877) + v * (r + .286), up * (join + 4.19) + v * .201, .043, .049, ridge);
        }
        b.tube(up * (join + 4.14), up * (join + 4.73), .059, ridge, 8, true);
    } else {
        auto arc = [&](int i) {
            return std::array<double, 2>{join + .56 + 3.26 * std::sin(i * .189),
                                         (r + .442) * std::cos(i * .189)};
        };
        for (int i = 0; i < 8; ++i) {
            auto [h0, r0] = arc(i);
            auto [h1, r1] = arc(i + 1);
            loft(b, h0, h1, r0, r1, 24, metal, i == 7);
            for (int k = 0; k < 24; k += 2) {
                Vec3 dir = ring(k * pi / 12.);
                b.beam(dir * r0 + up * h0, dir * r1 + up * h1, .035, .05, {0x67675b, steel});
            }
        }
    }
}

void fantail(Builder& b, Mill m) {
    Vec3 p = up * (m.shoulder + .59) - south * 2.65;
    Vec3 tail = up * (m.hub + 1.69) - south * (m.murphy ? 7.79 : 7.16);
    b.box({0, p.y, p.z - 2.27}, 1.625, .228, 5.622, darkOak);
    Paint structural = m.murphy ? plaster : darkOak;
    for (int s : {-1, 1}) {
        Vec3 pivot = tail + east * (s * .54);
        Vec3 a = p + east * (s * .67), c = a - south * 4.906;
        b.beam(a, c, .219, .261, structural);
        b.beam(a, pivot, .17, .177, structural);
        b.beam(c, pivot, .16, .186, structural);
        b.beam(c, a + up * 1.79, .156, .148, structural);
        b.beam(a + up * 1.79, pivot, .117, .132, structural);
    }
    double r = m.murphy ? 1.866 : 1.574;
    Vec3 center = tail + east * 1.12;
    b.tube(tail - east * .93, center + east * .134, .143, charcoal, 10, true);
    b.tube(center - east * .138, center + east * .147, .327, bronze, 14, true);
    for (int j = 0; j < 24; ++j) {
        double a = j * pi / 12;
        Vec3 axis = up * std::cos(a) + south * std::sin(a);
        Vec3 next = up * std::cos(a + pi / 12) + south * std::sin(a + pi / 12);
        b.beam(center + axis * r, center + next * r, .087, .079, frame);
        b.beam(center + axis * (.63 * r), center + next * (.63 * r), .059, .063, bronze);
        if (j % 6 == 0)
            b.beam(center, center + axis * r, .067, .092, structural);
        Vec3 v = center + axis * .52, w = center + next * .53 - east * .095;
        Vec3 u = center + next * (r - .045) - east * .242, s = center + axis * (r - .044);
        b.quad(v, s, u, w, satin);
        b.quad(w, u, s, v, iron);
    }
}

void sails(Builder& b, Mill m) {
    Vec3 normal = unit(south + up * m.rake), vertical = cross(normal, east);
    Vec3 hub = up * m.hub + south * (m.murphy ? 5.28 : 4.91);
    b.tube(hub - normal * 3.65, hub + normal * .51, .49, charcoal, 14, true);
    b.tube(hub - normal * .343, hub + normal * .529, .72, frame, 12, true);
    b.tube(hub + normal * .45, hub + normal * .74, .396, darkOak, 12, true);
    for (int j = 0; j < 4; ++j) {
        double angle = m.angle + .5 * pi * j;
        Vec3 along = east * std::cos(angle) + vertical * std::sin(angle);
        Vec3 across = cross(normal, along);
        Vec3 root = hub + normal * (j % 2 ? .198 : -.198), tip = root + along * m.arm;
        Paint wood = m.murphy ? Paint{0xbab9b0} : Paint{0x685543};
        b.beam(root, tip, .372, .357, wood);
        b.beam(root + normal * .18, root + normal * .18 + along * 4.66, .269, .061, charcoal);
        for (int i = 0; i < 7; ++i) {
            Vec3 point = root + along * (.624 + i * .696);
            b.beam(point, point + along * .106, .46, .462, bronze);
        }
        // Each rib has its own pitch. The longitudinal battens follow the
        // twist from the broad sail root to the much flatter tip.
        double rootLength = 3.51;
        int ribs = int(std::round((m.arm - rootLength) / .305));
        auto spar = [&](double t, double fraction) {
            double pitch = .20 + .287 * (1. - t);
            Vec3 arm = root + along * std::lerp(rootLength, m.arm, t);
            return arm + (across * std::cos(pitch) + normal * std::sin(pitch)) * fraction *
                             (m.murphy ? 2.07 : 1.75);
        };
        for (int i = 0; i <= ribs; ++i) {
            double t = double(i) / ribs;
            b.beam(spar(t, -.161), spar(t, 1.), .071, .063, wood);
        }
        for (double f : {-.159, .383, .717, 1.}) {
            for (int i = 0; i < 5; ++i)
                b.beam(spar(i * .2, f), spar((i + 1) * .2, f), .059, .061, f < 0 ? darkOak : wood);
        }
    }
    fantail(b, m);
}

void mill(Builder& b, Vec3 site, Vec3 front, Mill model) {
    b.orient(site, front);
    b.start();
    tower(b, model);
    sails(b, model);
}

void cottageWindow(const Wall& w, double x, double y, double width, double height) {
    w.slab(x, y, .065, width + .199, height + .209, .171, white);
    w.face(x, y, .161, width, height, window);
    w.slab(x, y - .5 * height - .074, .117, width + .343, .099, .297, white);
    w.slab(x, y + .5 * height + .083, .127, width + .252, .108, .272, white);
    for (int k = 0; k < 3; ++k)
        w.face(x, y + height * k / 6., .174, width, k ? .034 : .062, white);
    for (int k = -2; k <= 2; ++k)
        w.face(x + k * width / 5., y + .25 * height, .181, .029, height * .5, white);
}

constexpr Paint redBrick{0x8b5643, weathered}, roofSlate{0x55565a, weathered};
void gable(const Wall& w, double half, double depth, double eave, double peak, Paint paint) {
    Vec3 back = w.out() * (-depth);
    Vec3 a = w.p(-half, eave, 0), c = w.p(half, eave, 0), ridge = w.p(0, peak, 0);
    w.b.triangle(a, c, ridge, paint);
    w.b.triangle(c + back, a + back, ridge + back, paint);
    Vec3 lip = w.out() * .196;
    Vec3 r = ridge + lip;
    Vec3 u = r + (a - ridge) * (1. + .134 / half), v = r + (c - ridge) * (1. + .134 / half);
    Vec3 cover = back - lip * 2.;
    w.b.quad(u, r, r + cover, u + cover, roofSlate);
    w.b.quad(r, v, v + cover, r + cover, roofSlate);
    for (auto p : {u, v}) {
        w.b.beam(p, r, .096, .131, white);
        w.b.beam(p + cover, r + cover, .096, .131, white);
        w.b.beam(p, p + cover, .128, .195, white);
    }
    w.b.beam(r, r + cover, .135, .154, slateGrey);
}

void millwrightCottage(Builder& b) {
    // West portico, three dormers and paired ridge chimneys from the
    // landmark designation. The gables look along the 16.6 m axis.
    b.orient({-6629.11, 0, 3094.49}, {.6079, 0, .794});
    b.start();
    b.box({0, 10.463, 0}, 7.45, 5.646, 16.604, redBrick);
    b.box({0, 8.891, 0}, 7.56, 1.251, 16.697, stone);
    gable({b, {0, 0, 8.302}, east}, 3.725, 16.604, 13.286, 16.649, redBrick);
    for (int s : {-1, 1}) {
        Wall end{b, {0, 0, s * 8.302}, east * s};
        for (int i : {-1, 1})
            cottageWindow(end, i * 1.764, 11.313, 1.113, 1.784);
        cottageWindow(end, 0, 14.446, .987, 1.212);
        b.box({.09, 16.495, s * 3.656}, .831, 1.491, .66, redBrick);
        b.box({.09, 17.256, s * 3.656}, .938, .158, .758, putty);
        b.box({.09, 17.344, s * 3.656}, .58, .053, .391, charcoal);
    }
    Wall west{b, {-3.725, 0, 0}, south}, rear{b, {3.725, 0, 0}, south * -1};
    for (int i = -1; i <= 1; ++i) {
        double z = 5.277 * i;
        if (i != 0)
            cottageWindow(west, z, 11.268, 1.274, 1.725);
        Wall dormer{b, {-3.337, 0, z}, south};
        dormer.slab(0, 14.091, -.821, 1.705, 1.803, 1.653, plaster);
        gable(dormer, .853, 2.73, 14.967, 15.806, white);
        cottageWindow(dormer, 0, 14.297, .919, 1.068);
    }
    for (int i : {-1, 1}) {
        cottageWindow(west, i * 1.69, 11.239, .745, 1.075);
        Vec3 foot = west.p(i * .984, 9.52, 1.421);
        b.tube(foot, foot + up * 2.806, .106, white, 9);
        b.tube(foot, foot + up * .169, .154, putty, 9);
        b.tube(foot + up * 2.714, foot + up * 2.861, .157, white, 9);
    }
    west.slab(0, 10.771, .054, 1.42, 2.61, .182, white);
    west.face(0, 10.761, .16, 1.19, 2.403, {0x35504c});
    west.slab(0, 10.755, .203, 1.196, .129, .142, plaster);
    west.slab(0, 12.344, .865, 2.57, .214, 1.793, white);
    west.slab(0, 9.348, .873, 2.563, .351, 1.951, stone);
    gable({b, {-5.385, 0, 0}, south}, 1.204, 1.734, 12.441, 13.33, plaster);
    steps(b, {-5.553, 9.521, 0}, {-6.46, 9.023, 0}, 2.1, 3);
    rear.slab(0, 14.115, -1.49, 6.517, 1.972, 2.026, plaster);
    rear.slab(0, 15.156, -1.579, 6.81, .174, 2.441, roofSlate);
    Wall shed{b, {3.257, 0, 0}, south * -1};
    for (int i = 0; i < 4; ++i)
        cottageWindow(shed, (i - 1.5) * 1.589, 14.388, .922, 1.031);
    for (double z : {-5.382, -2.487, 1.4, 5.8})
        cottageWindow(rear, z, 11.27, 1.081, 1.722);
}

void utilityBuilding(Builder& b) {
    // Low service building behind the Dutch mill. Retain the surveyed
    // 6.3 x 7.5 m footprint and keep the roof below the surrounding trees.
    b.orient({-6728.93, 0, 2499.75}, {-.058, 0, .998});
    b.start();
    b.box({0, 9.854, 0}, 6.269, 5.171, 7.5, {0x988779, weathered});
    gable({b, {0, 0, 3.75}, east}, 3.134, 7.5, 12.439, 14.616, {0x8b7865, weathered});
    Wall front{b, {0, 0, 3.75}, east};
    front.slab(0, 9.91, .045, 2.364, 2.721, .15, white);
    front.face(0, 9.858, .147, 2.169, 2.564, {0x5a554f});
    front.slab(0, 9.91, .186, .05, 2.681, .075, satin);
    front.louver(0, 13., .75, .536, 5);
    for (int s : {-1, 1}) {
        Wall side{b, {3.135 * s, 0, 0}, south * (-s)};
        for (int i = -1; i <= 1; ++i)
            cottageWindow(side, i * 2.164, 11.079, .936, 1.353);
    }
}

// The lower, round-ended collecting basin is a different elevation from
// the main bath. The latter follows the reed line around its landward side.
constexpr double bathLevel = 5.545, collectorLevel = 3.86;
constexpr Section baths[] = {
    {4.12, -20.86, 3.2},    {4.81, -20.84, 11.44},   {7.51, -20.78, 16.78},  {10.08, -20.71, 18.63},
    {12.4, -20.69, 23.62},  {16.94, -20.65, 26.53},  {22.78, -20.61, 27.15}, {27.01, -20.59, 26.56},
    {31.7, -20.54, 27.19},  {37.2, -20.47, 26.68},   {42.15, -20.45, 25.24}, {46.95, -20.41, 22.68},
    {51.18, -20.38, 18.22}, {53.56, -20.31, 14.84},  {55.84, -20.28, 11.02}, {60.26, -20.27, 9.26},
    {67.56, -20.15, 7.42},  {69.13, -20.14, 4.44},   {71.2, -20.12, .35},    {71.82, -20.11, -3.16},
    {74.2, -20.08, -8.9},   {75.37, -20.03, -14.11}, {78.47, -19.98, -17.13}};
constexpr Section collector[] = {
    {-28.06, -19.37, -13.2}, {-26., -22.59, -10.08},  {-22.44, -25.72, -6.13}, {-19.43, -26.91, -3.18},
    {-15.1, -27.55, -1.53},  {-11.17, -27.41, -1.18}, {-7.17, -26.32, -1.05},  {-3.44, -24.05, -.89},
    {-1.8, -21.87, -.48},    {.06, -18.93, .01},      {1.62, -15.09, .69},     {2.84, -10.36, 1.353},
};

bool inside(std::span<const Section> outline, double x, double z) {
    if (z < outline.front().z || z > outline.back().z)
        return false;
    for (size_t i = 1; i < outline.size(); ++i) {
        auto a = outline[i - 1], c = outline[i];
        if (z > c.z)
            continue;
        double t = (z - a.z) / (c.z - a.z);
        return x >= std::lerp(a.left, c.left, t) && x <= std::lerp(a.right, c.right, t);
    }
    return false;
}

void wetland(Builder& b, std::span<const Section> bank, double level, Paint body, Detail& d) {
    for (size_t j = 1; j < bank.size(); ++j) {
        auto q = bank[j - 1], r = bank[j];
        Vec3 a{q.left, level, q.z}, c{r.left, level, r.z};
        Vec3 e{q.right, level, q.z}, f{r.right, level, r.z};
        b.quad(a, c, f, e, body);
        if (level == collectorLevel)
            continue;
        int tufts = int(std::ceil(length(f - e) * 3.6));
        auto rim = [](Vec3 p) { return p - east * .34 + up * .078; };
        b.quad(rim(e), rim(f), f + east * 2. - up * .27, e + east * 2. - up * .27, {0x706744, weathered});
        b.quad(rim(e) - east * .49 - up * .19, rim(f) - east * .49 - up * .19, rim(f), rim(e), {0x71643e});
        for (int i = 0; i < tufts; ++i) {
            double t = d.draw();
            Vec3 p = e + (f - e) * t + east * d.range(-.61, 1.);
            reeds(b, d, p, d.range(.2, 1.07));
            if (i % 3 == 0)
                fragment(b, d, p + east * .17, d.range(.12, .34), {0x786d54, weathered});
        }
    }
}

void seawall(Builder& b, Detail& d) {
    constexpr Paint rocks[] = {{0x57514b, weathered},
                               {0x6c6359, weathered},
                               {0x4e4c47, weathered},
                               {0x776e61, weathered},
                               {0x887867, weathered}};
    constexpr Paint cap[] = {{0xaaa492, weathered}, {0xbab3a3, weathered}, {0x9f9a8c, weathered}};
    // Slightly oblique concrete wall. The landward shelf has a low lip
    // and the seaward side rests on several courses of protected stone.
    auto point = [](double z) { return Vec3{-20.82 + .0108 * z, 5.87, z}; };
    for (int k = 0; k < 28; ++k) {
        Vec3 a = point(k * 2.93 - .61), c = point((k + 1) * 2.93 - .61);
        b.beam(a - up * 1.97, c - up * 1.97, 2.081, 3.94, {0x7b776b, weathered});
        b.beam(a - up * .126, c - up * .126, 2.211, .292, cap[k % 3]);
        b.beam(a - east * .935 + up * .085, c - east * .935 + up * .085, .27, .224, stone);
        b.beam(a - east * 2. - up * 1.013, c - east * 2. - up * 1.013, 2.142, 1.264, {0x837c69, weathered});
        b.beam(a - east * 2.5 - up * 2.99, c - east * 2.5 - up * 2.99, 3.005, 3.916, {0x6a6054, weathered});
        if (k % 5 == 2) {
            Vec3 footing = a - east * 1.256 - up * .29;
            b.tube(footing, footing + up * .564, .045, bronze, 6, true);
        }
        for (int j = 0; j < 15; ++j) {
            double t = d.draw();
            Vec3 place = a + (c - a) * d.draw() - east * (1.72 + 5.85 * t) - up * (.691 + 2.47 * t);
            double size = d.range(.471, 1.596);
            fragment(b, d, place, size, rocks[int(d.draw() * 5)]);
        }
    }
}

void remnant(Builder& b, Detail& d, Vec3 a, Vec3 c, double thickness, double depth) {
    b.beam(a - up * (depth * .5), c - up * (depth * .5), thickness, depth, {0x988e7c, weathered});
    Vec3 v = unit(cross(c - a, up));
    int sections = std::max(1, int(std::ceil(length(c - a) / 1.88)));
    for (int i = 0; i < sections; ++i) {
        Vec3 p = a + (c - a) * (double(i) / sections), q = a + (c - a) * (double(i + 1) / sections);
        double rise = d.range(-.04, .039);
        b.beam(p + up * rise, q + up * rise, thickness + .08, .151, salt);
        b.beam(p - up * .139, q - up * .139, thickness + .028, .192, marine);
        for (int side : {-1, 1}) {
            Vec3 sidewall = v * (side * .496 * thickness);
            double damp = std::min(depth, .492);
            b.beam(p + sidewall - up * damp, q + sidewall - up * damp, .035, .124, {0x726b55, weathered});
            if (d.draw() < .4) {
                Vec3 spall = p + sidewall + (q - p) * d.draw();
                fragment(b, d, spall - up * .17, d.range(.097, .276), stone);
            }
        }
    }
}

void brickwork(Builder& b, Detail& d) {
    // Parallel walls of the crumbling boiler rooms. Broken brick courses
    // climb out of the surviving concrete instead of forming a full roof.
    const Vec3 z = unit({.426, 0, 1}), x = cross(up, z);
    Vec3 start{4.814, 7.11, -10.1};
    remnant(b, d, start, start + x * 6.602, .56, 3.046);
    constexpr Paint brick[] = {{0x8d594c, weathered},
                               {0x9a6351, weathered},
                               {0x795142, weathered},
                               {0x755446, weathered},
                               {0x9f6e57, weathered}};
    // The wall facing the large pool is largely intact, with a much
    // lighter salt line just above the water.
    Vec3 front = start + z * 15.42;
    b.beam(front - up * .11, front + x * 6.8 - up * .11, .811, 2.646, marine);
    b.beam(front - up * .996, front + x * 6.79 - up * .996, .842, .631, salt);
    for (int k = 0; k < 4; ++k) {
        Vec3 p = start + x * (k * 2.232);
        Vec3 end = p + z * 15.38;
        remnant(b, d, p, end, .43, 2.921);
        for (int i = 0; i < 21; ++i) {
            double s = (i + .5) * .732;
            Vec3 base = p + z * s;
            int rows = int(1.7 + d.draw() * 2.74);
            if (s < 2.9)
                rows += int(5.742 - 1.63 * s);
            if (s > 11.)
                rows += int((s - 11.) * 2.24);
            auto h = rows * .111;
            b.beam(base - z * .367 + up * (h * .5), base + z * .367 + up * (h * .5), .394, h,
                   {0xa49983, weathered});
            for (int j = 0; j < rows; ++j) {
                Vec3 course = base + up * (.111 * j + .071);
                for (int t : {-1, 1}) {
                    Vec3 q = course + z * (t * .18 + (j % 2) * .09);
                    Paint tint = brick[int(d.draw() * 5)];
                    if (j == rows - 1)
                        b.beam(q - z * .173, q + z * .173, .425, .124, tint);
                    else
                        for (int side : {-1, 1})
                            b.panel(q + x * (side * .207), z * (side * -.171), up * .047, tint);
                }
            }
        }
        if (k == 3)
            continue;
        remnant(b, d, p + z * 7.16, p + x * 2.231 + z * 7.16, .506, 2.085);
        b.beam(p + x * 1.11 - up * .773, p + z * 15.18 + x * 1.11 - up * .773, 1.967, 1.19, stone);
        for (int j = 0; j < 3; ++j) {
            Vec3 step = p + z * (j * 4.15 + .61) + up * (.581 - .163 * j);
            b.beam(step, step + x * 2.22, .659, .465, marine);
        }
        for (int i = 0; i < 18; ++i) {
            double u = d.range(.33, 1.92), v = d.range(.48, 14.86);
            Vec3 spot = p + x * u + z * v - up * d.range(.063, .33);
            fragment(b, d, spot, d.range(.188, .481), i % 3 ? brick[1] : stone);
            if (i % 4 == 0)
                reeds(b, d, spot, .483);
        }
    }
}

// Point Lobos rises abruptly over the north basin. The inland DEM
// rounds this cut across several metres. Recover its crest and toe from
// sections of the return cloud, with split faces between the sections.
struct Bluff {
    double x, toe, base, lip, height;
};
constexpr Bluff bluff[] = {
    {-55.2, -42.51, 2.92, -57.68, 12.4},   {-50.3, -41.17, 3.35, -56.72, 13.48},
    {-45.6, -37.56, 4.24, -52.48, 16.61},  {-42.78, -36.99, 4.06, -43.21, 17.794},
    {-38.39, -35.74, 3.89, -41.2, 17.82},  {-35.36, -35.53, 3.62, -40.31, 17.84},
    {-31.64, -35.82, 3.86, -40.96, 17.81}, {-27.26, -35.37, 3.9, -42.24, 17.79},
    {-22.25, -34.46, 4.37, -43.24, 17.92}, {-18.29, -32.12, 5.41, -43.85, 17.91},
    {-14.83, -32.02, 5.96, -44.46, 18.02}, {-11.41, -30.28, 5.71, -45.88, 18.11},
    {-8.21, -30.03, 6.16, -45.92, 18.12},  {-4.31, -31.31, 6.54, -43.43, 18.14},
    {-.48, -30.55, 6.91, -43.12, 18.05},   {5.88, -28.17, 6.87, -42.74, 17.93},
    {10.72, -27.61, 7.31, -42.3, 17.88},   {17.03, -24.33, 8.45, -41.25, 17.31},
    {20.8, -25.14, 7.81, -41.62, 16.46},   {24.77, -28.88, 7.16, -42.33, 14.26},
};

void bluffFace(Builder& b, Detail& d) {
    constexpr Paint sandstone[] = {{0x917967, weathered}, {0x736354, weathered}, {0x867060, weathered},
                                   {0x8b7560, weathered}, {0xa28973, weathered}, {0xa58f74, weathered}};
    constexpr int bands = 13;
    std::array<Vec3, bands + 2> previous{};
    for (size_t j = 1; j < std::size(bluff); ++j) {
        auto a = bluff[j - 1], c = bluff[j];
        int split = int(std::ceil((c.x - a.x) / .86));
        for (int k = j == 1 ? 0 : 1; k <= split; ++k) {
            double t = double(k) / split;
            double x = std::lerp(a.x, c.x, t), base = std::lerp(a.base, c.base, t),
                   high = std::lerp(a.height, c.height, t);
            double z = std::lerp(a.toe, c.toe, t), lip = std::lerp(a.lip, c.lip, t);
            std::array<Vec3, bands + 2> column{};
            double offset = d.range(-.29, .29);
            double tilt = .91 * std::sin(x * .446) + .20 * std::sin(x * 1.94);
            double regular = std::clamp((x + 51.) * .12, .0, 1.) * std::clamp((12. - x) * .08, .0, 1.);
            high -= regular * (.58 - .48 * std::sin(x * .339) - .22 * std::cos(x * .928));
            for (int i = 0; i <= bands; ++i) {
                double w = double(i) / bands;
                double q = i == bands ? 1. : std::max(.0, w + d.range(-.019, .019));
                double line = std::lerp(z, lip, q);
                double joint = std::sin(q * pi);
                double y = std::lerp(base - .85, high, q);
                double layer = .47 * std::sin(y * 1.016 + .44 * x) + .41 * std::sin(1.22 * x - .916 * y);
                double forward = joint * (1.22 + tilt + layer + offset + d.range(-.49, .49));
                column[i] = {x + joint * (.377 * std::sin(x * .384 - y * .77) + d.range(-.142, .142)), y,
                             line + forward};
            }
            column.back() = {x, high - 1.28, lip - 7.55};
            if (k > 0) {
                unsigned m = unsigned(d.draw() * 3);
                for (int i = 0; i <= bands; ++i) {
                    Paint color = i == bands ? Paint{0xab9675, weathered}
                                             : sandstone[(i < 4 ? 0 : 2) + (m + unsigned(d.draw() * 3)) % 4];
                    b.triangle(previous[i], column[i], column[i + 1], color);
                    b.triangle(previous[i], column[i + 1], previous[i + 1], color);
                }
            }
            if (x < -30.7 || x > -24.81) {
                for (int i = 0; i < 3; ++i) {
                    double h = d.range(.52, 1.67);
                    double distance = d.range(.19, 1.31);
                    fragment(b, d, {x, base + h * .23, z + distance}, h, sandstone[(j + i) % 6]);
                }
            }
            if (k % 2 == 1)
                reeds(b, d, column[bands] - up * .11, .378);
            previous = column;
        }
    }

    // The mouth of the tidal conduit is visible behind the low retaining
    // wall. Its lining is deliberately recessed behind an irregular rock rim.
    Vec3 opening{-27.56, 4.23, -34.64};
    Vec3 centre = opening + up * .17;
    auto arch = [](int k) {
        auto a = pi * k / 12.;
        return Vec3{1.934 * std::cos(a), 3.08 * std::sin(a), 0};
    };
    for (int k = 0; k < 12; ++k) {
        Vec3 a = arch(k), c = arch(k + 1);
        b.triangle(centre, opening + a, opening + c, {0x151311});
        b.quad(opening + a, opening + a + south * .664, opening + c + south * .664, opening + c,
               {0x44372a, weathered});
        fragment(b, d, opening + a * 1.19 + south * .17, d.range(.61, .928), sandstone[k % 6]);
    }
    b.box({-27.54, 3.841, -33.364}, 3.99, .833, 2.86, {0x736658, weathered});
    remnant(b, d, {-36.79, 4.82, -32.19}, {-29.37, 4.84, -33.14}, .544, 3.416);
    remnant(b, d, {-24.37, 4.29, -31.97}, {-18.21, 4.32, -30.876}, .682, 1.914);
    // The short stairway on the point is independent of the pool walls.
    steps(b, {-46.49, 17.85, -56.82}, {-53.36, 6.14, -45.76}, 1.388, 55);
    b.box({-53.35, 5.121, -44.728}, 2.41, 2.026, 2.613, stone);
    for (int i = 0; i < 16; ++i) {
        double t = (i + .5) / 16.;
        auto p = Vec3{-46.49, 17.85, -56.82} + Vec3{-6.87, -11.71, 11.06} * t;
        fragment(b, d, p - up * 2.49, 1.991, sandstone[(i * 7) % 6]);
    }
    for (int i = 0; i < 30; ++i) {
        double t = d.draw(), s = d.range(-1.35, 1.23);
        Vec3 toe{-49.2 + 14. * t, 2.31, -39.9 + 7.71 * t + s};
        fragment(b, d, toe, d.range(1.01, 2.06), sandstone[i % 6]);
    }
}

void ruins(Builder& b) {
    Detail d{18960314u};
    wetland(b, baths, bathLevel, {0x3c4441, lagoon}, d);
    wetland(b, collector, collectorLevel, {0x5c5f40, lagoon}, d);
    seawall(b, d);
    // Broken pool dividers. Open the wide gap on the short arm of the L.
    remnant(b, d, {-20.78, 6.002, 4.583}, {.622, 6.002, 4.583}, 1.43, 3.973);
    remnant(b, d, {-20.609, 6.034, 13.96}, {-5.71, 6.034, 13.96}, 1.089, 2.221);
    remnant(b, d, {-1.12, 5.984, 4.774}, {-1.01, 5.984, 14.21}, 1.742, 2.441);
    b.box({-.069, 5.247, 7.3}, 3.552, 1.61, 6.257, concrete);
    b.box({-.22, 6.042, 7.3}, 3.572, .159, 6.209, salt);
    remnant(b, d, {.52, 5.921, 5.282}, {8.27, 5.921, 2.362}, .708, 2.613);
    remnant(b, d, {2.64, 5.41, 3.857}, {-1.954, 5.41, -16.712}, .652, 2.86);
    remnant(b, d, {4.682, 5.917, -11.428}, {9.634, 5.917, 2.063}, .842, 3.35);
    remnant(b, d, {-1.994, 5.685, -16.652}, {13.912, 5.685, -14.917}, .582, 2.664);
    for (size_t i = 1; i < std::size(collector); ++i) {
        auto q = collector[i - 1], r = collector[i];
        double y = i > 7 ? 5.196 : 5.382;
        remnant(b, d, {q.left, y, q.z}, {r.left, y, r.z}, 1.16, 3.515);
        if (i > 5)
            remnant(b, d, {q.right, 4.68, q.z}, {r.right, 4.68, r.z}, .723, 1.929);
    }
    for (int i = 0; i < 52; ++i) {
        Vec3 p{d.range(-28.3, -10.1), d.range(3.27, 4.042), d.range(-28.3, -21.1)};
        fragment(b, d, p, d.range(.372, 1.094), i % 4 == 0 ? stone : Paint{0x746f57, weathered});
        if (i % 2)
            reeds(b, d, p, .486);
    }
    brickwork(b, d);
    b.start();
    bluffFace(b, d);
}

} // namespace

void cliffHouse(Builder& b) {
    b.orient(houseSite, alongHouse);
    b.start();
    diningRoom(b);
    oceanBalcony(b);
    b.start();
    pavilion(b);
    b.start();
    terraces(b);
}
void cameraObscura(Builder& b) {
    b.orient({-7136.92, 0, 1637.4}, {-.3714, 0, .9285});
    b.start();
    camera(b);
}
void sutroBaths(Builder& b) {
    b.orient(bathSite, south);
    b.start();
    ruins(b);
}
void dutchWindmill(Builder& b) {
    mill(b, {-6713.32, 0, 2508.25}, {-.997, 0, .073}, dutch);
    utilityBuilding(b);
}
void murphyWindmill(Builder& b) {
    mill(b, {-6650.05, 0, 3113.32}, {-.993, 0, -.124}, murphy);
    millwrightCottage(b);
}

// Called only with the same Bay height field that enables these landmarks.
// Use the actual cross sections of the promenade and the two water planes.
// Preserve the higher ground wherever a bank cuts through a section.
double surface(double x, double z, double terrain) {
    Vec3 position{x, 0, z};
    if (z > 1520.) {
        Vec3 local = position - houseSite;
        auto axis = unit(alongHouse);
        double u = dot(local, cross(up, axis)), v = dot(local, axis);
        if (std::abs(v - stairStart.z) <= stairWidth * .5 && u > stairFoot.x && u < stairStart.x) {
            double t = (u - stairFoot.x) / (stairStart.x - stairFoot.x);
            return std::max(terrain, std::lerp(stairFoot.y, stairStart.y, t));
        }
        if (inside(deck, u, v))
            return std::max(terrain, promenade);
        return terrain;
    }
    Vec3 bath = position - bathSite;
    if (bath.z > -.61 && bath.z < 81.43 && std::abs(bath.x + 20.82 - .0108 * bath.z) < 1.102)
        return std::max(terrain, 5.89);
    if (bath.z >= 3.88 && bath.z <= 5.29 && bath.x >= -20.78 && bath.x <= .622)
        return std::max(terrain, 6.078);
    if (bath.z >= 13.399 && bath.z <= 14.52 && bath.x >= -20.609 && bath.x <= -5.71)
        return std::max(terrain, 6.11);
    if (bath.z >= 4.77 && bath.z <= 14.21 && std::abs(bath.x + 1.065) < .864)
        return std::max(terrain, 6.06);
    if (inside(baths, bath.x, bath.z))
        return std::max(terrain, bathLevel);
    if (inside(collector, bath.x, bath.z))
        return std::max(terrain, collectorLevel);
    return terrain;
}
bool replaces(float east, float south, float height) {
    // district.cpp supplies arithmetic means of Overture footprint vertices.
    // Check height as well so nearby outbuildings survive independently.
    if (east > -6600 || east < -7160 || south < 1350 || south > 3150)
        return false;
    auto hit = [&](float x, float z, float h) {
        return std::abs(east - x) < 1.35f && std::abs(south - z) < 1.35f && std::abs(height - h) < .65f;
    };
    return hit(-7119.41f, 1611.31f, 7) || hit(-7137.99f, 1639.17f, 6) || hit(-7089.83f, 1397.55f, 2.3f) ||
           hit(-6713.17f, 2508.79f, 13) || hit(-6651.46f, 3113.31f, 10) || hit(-6629.11f, 3094.49f, 6) ||
           hit(-6728.93f, 2499.75f, 6.15f);
}
} // namespace frog::landsEnd
