#include "tokyo.hpp"
#include <algorithm>
#include <array>

namespace frog {
namespace {
using namespace architecture;

// The high byte selects the same metre-scale glazing and lit interiors
// as the other cities. Only the building envelope and its trim are baked.
constexpr Paint glassBlue{0xc44a6879, facade}, softBlue{0xf4738b97, facade}, charcoal{0xd436434e, facade},
    ribbon{0xa4758285, facade}, lightRibbon{0xa4a3abad, facade}, bronze{0xe46d5e50, facade},
    pale{0x90d3cfc2, facade}, units{0x918c827a, facade}, smoke{0x3a4951, glass}, bright{0xe9e8e0, steel},
    trim{0xc7cdd1, steel}, titanium{0x9aabb1, steel}, graphite{0x3c454d, steel}, rim{0x747b81, steel},
    black{0x191e26}, concrete{0x989c9c}, gravel{0x6f7271}, warm{0xc69f72, lamp}, soffit{0x775f43, lamp},
    neon{0x60949e, lamp}, led{0xc0d7e3, lamp}, porcelain{0xe1deda}, jade{0x346675, glass};
constexpr Vec3 east{1., 0., 0.}, south{0., 0., 1.};
constexpr double tau = 2. * pi;

// Keep floor height and window pitch continuous at a curved corner.
void wall(Builder& b, Vec3 a, Vec3 c, Vec3 d, Vec3 e, Paint paint, double u = 0.) {
    auto n = unit(cross(c - a, e - a)), t = unit(Vec3{c.x - a.x, 0, c.z - a.z});
    auto& m = b.meshes.back();
    auto i = uint32_t(m.vertices.size());
    for (auto p : {a, c, d, e})
        b.vertex(p, n, u + dot(p - a, t), p.y, paint);
    m.indices.insert(m.indices.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
}

// Plans wind counterclockwise on an east/south chart. All are convex.
template <size_t N>
void shell(Builder& b, const std::array<Vec3, N>& plan, double low, double high, Paint paint,
           Paint roof = gravel) {
    for (size_t i = 0; i < N; ++i) {
        Vec3 a = plan[i], d = plan[(i + 1) % N];
        wall(b, a + up * low, d + up * low, d + up * high, a + up * high, paint);
        if (i && i + 1 < N)
            b.triangle(plan[0] + up * high, a + up * high, d + up * high, roof);
    }
}

void block(Builder& b, Vec3 center, double w, double d, double y0, double y1, Paint paint,
           Paint roof = gravel) {
    Vec3 u = east * (w * .5), v = south * (d * .5);
    shell(b, std::array{center - u - v, center - u + v, center + u + v, center + u - v}, y0, y1, paint, roof);
}
void plant(Builder& b, Vec3 center, double w, double d, double h) {
    block(b, center, w, d, -.1, h, charcoal, rim);
    for (int s : {-1, 1}) {
        auto p = center + east * (s * .239 * w) + up * h;
        double r = std::min(.18 * w, .294 * d);
        b.tube(p, p + up * .48, r, titanium, 12, true);
        b.tube(p + up * .43, p + up * .52, r * .84, graphite, 12, true);
        b.tube(p + up * .48, p + up * .57, r * .26, rim, 8, true);
        for (int k = 0; k < 3; ++k) {
            auto t = ring(k * pi / 3, r * .85);
            b.beam(p - t + up * .57, p + t + up * .57, .081, .066, trim);
        }
    }
}

// First eight families in ShopSigns, with a choice of sixteen words in
// katakana (even) or Latin (odd). Upper IDs select graphic programmes.
enum Poster : uint32_t {
    spark = 128,
    north = 137,
    coffee = 145,
    lime = 154,
    bloom = 164,
    stereo = 171,
    islands = 179,
    watch = 188
};

// A freestanding bank of signs can bend around a street corner. UVs
// travel the full length of the image even when several facets share it.
struct Front {
    Vec3 base, right, face;
    double span;
    Front(Vec3 left, Vec3 end)
        : base((left + end) * .5), right(unit(end - left)), face(cross(right, up)), span(length(end - left)) {
    }
    Vec3 p(double x, double y, double z = 0.) const { return base + right * x + up * y + face * z; }
    void rail(Builder& b, double y, double h, double z, Paint paint, double w = 0., double x = 0.,
              double depth = .19) const {
        auto v = right * ((w > 0. ? w : span) * .5);
        auto a = p(x, y, z);
        b.beam(a - v, a + v, depth, h, paint);
    }
    void pane(Builder& b, double x, double y, double w, double h, double z, Paint paint) const {
        b.panel(p(x, y, z), right * (w * .5), up * (h * .5), paint);
    }
    void sign(Builder& b, double x, double y, double w, double h, double z, uint32_t artwork, double sag = 0.,
              double from = 0., double to = 1.) const {
        auto dims = uint32_t(std::round(w * 100. / (to - from))) | (uint32_t(std::round(h * 100.)) << 12u) |
                    (artwork << 24u);
        Paint paint{dims, displayBoard};
        int count = sag > 0. ? 10 : 1;
        auto corner = [&](double u, double v) {
            return p(x + .5 * w * u, y - .5 * h * v, z + sag * (1. - u * u));
        };
        auto& m = b.meshes.back();
        for (int j = 0; j < count; ++j) {
            double l = 2. * j / count - 1., r = 2. * (j + 1) / count - 1.;
            auto a = corner(l, 1.), c = corner(r, 1.);
            auto n = unit(cross(c - a, up));
            auto i = uint32_t(m.vertices.size());
            double u = (1. + l) * (to - from) + 2. * from - 1., v = (1. + r) * (to - from) + 2. * from - 1.;
            b.vertex(a, n, u, 1, paint);
            b.vertex(c, n, v, 1, paint);
            b.vertex(corner(r, -1.), n, v, -1, paint);
            b.vertex(corner(l, -1.), n, u, -1, paint);
            m.indices.insert(m.indices.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
            if (sag > 0.) {
                b.beam(a, c, .159, .124, graphite);
                b.beam(corner(l, -1.), corner(r, -1.), .159, .124, graphite);
            }
        }
        if (sag <= 0.)
            rail(b, y, h + .16, z - .113, graphite, w + .16, x, .181);
    }
    void shop(Builder& b, uint32_t name) const {
        int bays = std::max(2, int(std::round(span / 1.9)));
        for (int i = 0; i < bays; ++i) {
            double x = span * ((i + .5) / bays - .5);
            pane(b, x, 2., span / bays - .09, 4.1, .12, i % 5 == 2 ? smoke : Paint{0xf1d4a7, litOffice});
            b.beam(p(x - span / bays * .5, .02, .19), p(x - span / bays * .5, 4.52, .19), .124, .125, trim);
            if (i % 5 != 2) {
                rail(b, 3.49, .14, .187, i % 3 ? led : warm, span / bays - .14, x, .04);
                rail(b, 3.07, .063, .171, warm, span / bays - .19, x, .054);
                rail(b, .24, .24, .137, graphite, span / bays - .15, x, .12);
                for (double y : {.7, 1.6, 2.48}) {
                    rail(b, y, .083, .184, titanium, span / bays - .135, x, .059);
                    uint32_t row = uint32_t(i * 11 + int(y * 100.));
                    if (row % 3) {
                        // Grouped merchandise behind the canopy and door
                        // frames. Small lit shelf edges survive at night.
                        constexpr Paint goods[]{{0x805243}, {0xa28e70}, {0x4b5569}, {0x858379}};
                        for (uint32_t j = 0; j < 4; ++j) {
                            auto index = (row + j * 3) % std::size(goods);
                            double h = .16 + .046 * double(index);
                            pane(b, x + span / bays * (double(j) - 1.5) * .201, y + h * .5 + .027,
                                 span / bays * .169, h, .172, goods[index]);
                        }
                    }
                    if (row % 2)
                        pane(b, x, y - .047, span / bays - .21, .041, .188, soffit);
                }
            }
            if (i % 5 == 2)
                b.beam(p(x + .47, 1., .26), p(x + .47, 1.84, .26), .045, .045, bright);
        }
        rail(b, 3.53, .091, .22, titanium);
        rail(b, 4.13, .36, .46, graphite, 0., 0., .95);
        rail(b, 4.02, .053, .95, warm);
        sign(b, .0, 4.85, std::min(8., span * .83), 1.09, .31, name);
    }
};

// Shibuya Station. The display façades follow the surveyed corners.
// Screen contents and shop tenants are original local programmes.
void qfront(Builder& b) {
    constexpr Vec3 a{-16.74, 0, 2.83}, c{-.08, 0, 11.63}, d{6.19, 0, 10.71}, e{16.64, 0, 5.18};
    constexpr std::array plan{Vec3{-14.94, 0, -11.64}, a, c, d, e, Vec3{15.82, 0, -11.64}};
    shell(b, plan, -2.3, 43.8, smoke);
    Front eastWall(e, plan.back());
    for (int i = 0; i <= 22; ++i) {
        double x = eastWall.span * (i / 22. - .5);
        b.beam(eastWall.p(x, 4.3, .15), eastWall.p(x, 42.91, .15), .5, .28, i % 4 ? trim : soffit);
    }
    eastWall.shop(b, 106);
    eastWall.sign(b, -1.97, 21.16, 10.17, 14.98, .45, lime);
    for (double y : {5.52, 13.48, 33.9, 42.63})
        eastWall.rail(b, y, .2, .41, titanium);
    for (int j = 1; j <= 3; ++j) {
        Front f(plan[j], plan[j + 1]);
        f.shop(b, j == 1 ? 112u : (j == 2 ? 97u : 69u));
        int count = int(std::round(f.span / 1.04));
        for (int i = 0; i < count; ++i) {
            double x = f.span * ((i + .5) / count - .5);
            for (int k = 0; k < 8; ++k) {
                double height = k == 0 ? 4.67 : (k == 7 ? 5.48 : 4.01);
                double y = k == 0 ? 7.68 : (k == 7 ? 38.64 : 11.93 + (k - 1) * 4.01);
                Paint pane = k == 0 || k == 1 || ((i + 3 * k) % 11 < 3 && k != 4) ? Paint{0xefd9b7, litOffice}
                                                                                  : Paint{0x4f5d63, office};
                f.pane(b, x, y, f.span / count - .041, height, .141, pane);
            }
        }
        // The upper ribbon wraps around the corner. Q's Eye is a separate
        // 12.95 x 7.28 m display behind the glass fins on the west face.
        double before = j == 1 ? 0. : (j == 2 ? length(c - a) : length(c - a) + length(d - c));
        double width = length(c - a) + length(d - c) + length(e - d);
        f.sign(b, 0., 39.76, f.span + .14, 6.47, .29, spark, 0., before / width, (before + f.span) / width);
        if (j == 1) {
            f.sign(b, 1.89, 23.12, 12.95, 7.28, .279, north);
            f.sign(b, .64, 30.72, 16.43, 3.63, .28, 118);
            f.sign(b, .1, 11.13, 10.54, 1.34, .26, 112);
        } else if (j == 3) {
            f.sign(b, -.58, 24.37, 10.58, 8.71, .29, stereo);
            f.sign(b, -.58, 18.34, 10.58, 2.71, .29, 118);
            f.sign(b, -.58, 30.51, 10.58, 2.76, .29, 123);
            f.sign(b, -.52, 14.58, 9.98, 1.55, .282, 42);
        }
        for (int k = 0; k < 2; ++k) {
            int trusses = int(std::ceil(f.span / 6.5));
            double step = f.span / trusses;
            for (int i = 0; i < trusses; i++) {
                double x = f.span * (-.5 + double(i) / trusses);
                double y = k ? 33.61 : 5.62;
                b.beam(f.p(x, y, .499), f.p(x + step * .5, y + 5.2, .499), .113, .189, trim);
                b.beam(f.p(x + step * .5, y + 5.2, .499), f.p(x + step, y, .499), .113, .189, trim);
            }
        }
        for (int i = 0; i <= count; ++i) {
            double x = f.span * (double(i) / count - .5);
            b.beam(f.p(x, 5.3, .396), f.p(x, 44.88, .396), i % 5 ? .069 : .159, .158, i % 5 ? trim : bright);
        }
        for (int i = 0; i < 10; ++i)
            f.rail(b, 5.28 + 4.343 * i, i % 3 ? .071 : .129, .392, i % 3 ? titanium : trim);
        for (double y : {5.33, 13.48, 34.55, 44.35})
            f.rail(b, y, .24, .445, bright);
        for (double y : {5.55, 9.42, 13.19, 34.83, 42.96})
            f.rail(b, y, .119, .507, y > 20. ? led : warm);
        f.rail(b, 3.93, .11, .97, trim);
        f.rail(b, 44.82, .15, .157, trim, 0, 0, .739);
        for (int i = 0; i < count; ++i) {
            auto pos = f.p(f.span * ((i + .5) / count - .5), 34.28, .33);
            b.beam(pos, pos + f.face * .694, .052, .074, trim);
            b.box(pos + f.face * .69, .31, .143, .17, i % 4 ? graphite : led);
        }
    }
    plant(b, {-3., 43.79, -4.3}, 14., 9., 2.22);
    b.box({11.7, 44.61, -4.66}, 6.54, 1.77, 10.24, concrete);
}

void stationWest(Builder& b) {
    constexpr Vec3 left{-9.5, 0, 12.}, corner{15.41, 0, 9.49}, turn{20.88, 0, 6.46}, end{24.9, 0, 3.26},
        north{-4.12, 0, -23.4};
    constexpr std::array plan{left, corner, turn, end, north};
    shell(b, plan, -1.5, 26.41, lightRibbon);
    Front f(left, corner), t(corner, end), g(end, north);
    f.shop(b, 115);
    g.shop(b, 36);
    t.shop(b, 114);
    // Roof gantries stand above the concrete parapet. The daylight gap
    // between them is visible against the skyline from the station.
    for (auto q : {f, g}) {
        for (int i = 0; i < 4; ++i) {
            double x = q.span * ((i + .5) * .25 - .5);
            b.beam(q.p(x, 26.25, -.38), q.p(x, 34.54, -.38), .21, .21, rim);
            b.beam(q.p(x, 26.3, -3.48), q.p(x, 31.3, -.38), .132, .12, trim);
        }
        for (double y : {27., 30.43, 34.23})
            q.rail(b, y, .15, -.3, titanium);
    }
    f.sign(b, 3.65, 31.05, 16.2, 7.87, .17, 68);
    f.sign(b, -8.19, 31.04, 6.46, 7.82, .11, 101);
    g.sign(b, -7.03, 30.84, 18.5, 7.59, .134, 43);
    t.sign(b, -.42, 20.02, 11.04, 7.12, 1.18, coffee, 1.72);
    t.sign(b, -.48, 24.83, 11.14, 2.3, 1.19, 71, 1.74);
    t.sign(b, -.31, 11.87, 10.84, 8.22, 1.17, watch, .63);
    t.sign(b, -.49, 6.97, 10.94, 1.63, 1.21, 113);
    f.sign(b, 1.99, 21.69, 16.5, 7.86, .212, islands);
    f.sign(b, 9.28, 12.31, 2.26, 12.08, .367, 3);
    for (int i = 0; i < 4; ++i) {
        constexpr uint32_t shops[]{32, 41, 50, 58};
        f.sign(b, 2.13, 7.38 + 2.49 * i, 10.95, 1.97, .164, shops[i]);
        f.sign(b, -5.12, 7.38 + 2.49 * i, 3.36, 1.97, .188, 78u + uint32_t(i * 4));
    }
    for (auto gable : {t, f, g}) {
        gable.rail(b, 5.6, .31, .54, led);
        gable.rail(b, 26.64, .27, .57, trim);
    }
    g.sign(b, -10.57, 20.55, 8.05, 9.26, .255, coffee);
    g.sign(b, 3.89, 21.17, 13.51, 6.91, .268, 115);
    g.sign(b, 3.89, 15.12, 13.51, 2.48, .268, 67);
    g.sign(b, 3.89, 11.76, 13.51, 2.97, .268, 10);
    g.sign(b, 12.48, 17.53, 2.27, 16.03, .42, 83);
    g.sign(b, -5.34, 13.8, 1.91, 13.44, .59, 81);
    plant(b, {1, 26.41, -.5}, 8, 7, 2.7);
}

void westHub(Builder& b) {
    constexpr Vec3 a{-14.6, 0, 12.6}, c{9., 0, 15.}, d{11.9, 0, -13.1}, e{-8.9, 0, -15.5};
    constexpr std::array plan{a, c, d, e};
    shell(b, plan, -2.2, 37., pale);
    Front f(a, c);
    f.shop(b, 59);
    for (int i = 0; i < 6; ++i)
        f.sign(b, -8.67, 8.28 + 4.99 * i, 3.23, 4.28, .25, 1 + i * 19);
    f.sign(b, -6.28, 13.12, 1.72, 13.2, .394, 66);
    f.sign(b, 8.41, 13.22, 2.48, 13.38, .44, 116);
    for (int j = 0; j < 4; ++j)
        f.sign(b, .52, 7.69 + j * 3.74, 10.11, 2.71, .457, 32 * j + 4);
    f.sign(b, 7.81, 30.04, 3.26, 13.18, .517, 0);
    f.sign(b, 2.31, 29.82, 12.14, 12.67, .44, lime);
    f.sign(b, -.98, 21.95, 19.69, 2.26, .55, 12);
    for (int j = 0; j < 3; ++j)
        f.rail(b, 8.6 + j * 3.94, .43, .343, porcelain);
    plant(b, {-.72, 36.94, 1.16}, 9, 9.34, 2.8);
}

void shoppingGate(Builder& b) {
    constexpr std::array plan{Vec3{-10.02, 0, -23.25}, Vec3{-13.86, 0, -4.98}, Vec3{-13.85, 0, 3.68},
                              Vec3{1.1, 0, 24.5},      Vec3{10.21, 0, 23.12},  Vec3{17.08, 0, -10.75},
                              Vec3{6.94, 0, -22.92}};
    shell(b, plan, -2., 30.08, pale);
    for (int j : {4, 5, 6}) {
        Front f(plan[j], plan[(j + 1) % 7]);
        f.shop(b, j == 4 ? 11 : (j == 5 ? 16 : 35));
        for (int k = 0; k < 6; ++k) {
            double y = 7.5 + k * 3.85;
            f.pane(b, .0, y, f.span, 3.28, .099, k % 3 ? smoke : Paint{0x826a43, litOffice});
            f.rail(b, y - 1.75, .47, .175, k % 2 ? porcelain : trim);
            for (int i = 0; i < int(f.span / 2.); ++i) {
                double x = 2 * i - f.span * .5 + .28;
                b.beam(f.p(x, y - 1.66, .147), f.p(x, y + 1.66, .147), .114, .093, trim);
            }
        }
        if (j == 4) {
            f.sign(b, 7.78, 19.64, 2.91, 16.97, .24, 69);
            f.sign(b, -.41, 21.78, 11.3, 4.13, .245, 15);
            f.sign(b, -3.2, 34.32, 25.12, 8.06, .25, north);
        }
        if (j == 5) {
            f.sign(b, -.23, 34.45, 16.18, 8.28, .46, coffee, 1.23);
            f.sign(b, .0, 25.57, 15.19, 1.68, .45, 3);
            for (int k = 0; k < 3; ++k)
                f.sign(b, .0, 18.15 + k * 1.8, 14.83, 1.62, .38, 2 + k * 53);
            f.sign(b, 1.09, 12.3, 8.12, 5.2, .37, 23);
        }
        if (j == 6) {
            f.sign(b, -.04, 34.19, 16.31, 8.19, .272, islands);
            f.sign(b, -3.4, 15.96, 3.22, 19.1, .379, 0);
            f.sign(b, 1.14, 18.25, 3.75, 13.7, .39, 70);
        }
        for (int i = 0; i <= 3; ++i) {
            auto p = f.p(f.span * (i * .29 - .43), 30.05, -.411);
            b.beam(p, p + up * 8.51, .162, .142, graphite);
            b.beam(p - f.face * 3.41, p + up * 6.85, .142, .156, rim);
        }
    }
    plant(b, {.91, 29.97, -3.25}, 10.5, 17.82, 3.01);
}

void magnet(Builder& b) {
    constexpr Vec3 a{-6.41, 0, -31.94}, c{-17.09, 0, 19.26}, d{-9.87, 0, 28.39}, e{6.96, 0, 29.41};
    constexpr std::array plan{a, c, d, e, Vec3{9.32, 0, -23.33}};
    shell(b, plan, -2., 33.81, ribbon);
    Front f(a, c), g(c, d), h(d, e);
    f.shop(b, 15);
    g.shop(b, 60);
    h.shop(b, 23);
    f.sign(b, 16.13, 34., 16.08, 12.24, .38, lime);
    f.sign(b, 16.23, 17.13, 12.34, 19.26, .24, stereo);
    f.sign(b, 9.09, 15.13, 1.56, 18.9, .29, 51);
    for (int j = 0; j < 7; ++j)
        f.rail(b, 7.11 + 3.93 * j, .62, .29, porcelain, 31.17, -9.84);
    g.sign(b, 0, 34.11, 11.52, 11.44, .379, north, .517);
    g.sign(b, 0., 17.53, 10.92, 19.7, .195, bloom);
    h.sign(b, 0., 34.12, 16.75, 11.48, .24, islands);
    h.sign(b, 1.83, 18.01, 2.59, 18.12, .31, 72);
    for (int j = 0; j < 6; ++j)
        h.sign(b, -3.72, 7.52 + 3.56 * j, 7.69, 2.07, .25, 22 + j * 17);
    b.box({-1.66, 36., 14.15}, 14.32, 5.18, 24.12, concrete);
    plant(b, {-1., 33.67, -11.8}, 11., 19.98, 4.62);
}

void fashionTower(Builder& b) {
    constexpr Vec3 northwest{-17., 0, -20.34}, southedge{-13.21, 0, 30.12}, apex{25.2, 0, 11.26};
    constexpr std::array main{northwest, Vec3{-29.04, 0, 1.1}, southedge, apex, Vec3{4.5, 0, -9.}};
    shell(b, main, -1.88, 33.72, pale);
    Front f(southedge, apex);
    f.shop(b, 102);
    for (int j = 0; j < 7; ++j)
        f.rail(b, 6.47 + j * 3.98, .85, .17, porcelain);
    auto core = Vec3{25.6, 0, 9.31};
    b.tube(core - up * 1.7, core + up * 43., 6.31, trim, 32, true);
    for (double y : {3.8, 23.6, 24., 36.9, 41.78, 42.56})
        b.tube(core + up * y, core + up * (y + .25), 6.43, porcelain, 32, true);
    for (int j = 0; j < 10; ++j) {
        auto q = core + ring(j * tau / 10, 6.23);
        b.beam(q, q + up * 23, .26, .224, rim);
    }
    Front face(core + east * 4.65 + south * 5.13, core + east * 4.65 - south * 5.13);
    face.sign(b, 0, 34.24, 10.07, 4.27, .964, 31, 1.01);
    face.sign(b, 0, 14.38, 10.07, 15.82, .946, bloom, 1.);
    plant(b, {-9, 33.61, .0}, 18., 22., 4.59);
}

// The survey omits the open sides of the four metro entrances. The
// clear span leaves a raised canopy over the entrance, with a low dark
// balustrade around the stairwell and its own illuminated transit sign.
void subway(Builder& b, Vec3 center, double a) {
    Vec3 d = ring(-a * rad);
    Front f(center - d * 3.7, center + d * 3.7);
    for (double side : {-1., 1.}) {
        f.rail(b, 3.78, .24, side * 1.41, trim, 7.96);
        f.rail(b, 3.53, .13, side * 1.38, led, 7.63);
        f.rail(b, .19, 1.72, side * 1.27, graphite);
        f.rail(b, 1.14, .09, side * 1.28, titanium);
        for (double x : {-3.48, 0., 3.48})
            b.tube(f.p(x, -.45, side * 1.28), f.p(x, 3.94, side * 1.28), .126, trim, 8);
    }
    f.rail(b, 3.66, .21, .0, rim, 7.91, 0., 2.96);
    for (int k = -5; k <= 5; ++k) {
        auto p = f.p(.67 * k, 3.825);
        b.beam(p - f.face * 1.46, p + f.face * 1.46, .042, .071, titanium);
    }
    f.sign(b, 0., 3., 4.97, .93, 1.509, 224);
    Front back(f.p(3.7, 0., 1.26), f.p(3.7, 0., -1.26));
    back.sign(b, 0., 2.99, 2.54, .94, .193, 224);
}

void scramble(Builder& b) {
    subway(b, {-7.31, .21, -21.1}, -7.);
    subway(b, {-30.3, .17, -15.9}, -7.);
    subway(b, {30.67, .21, -3.18}, 47.);
    subway(b, {-33.11, -.49, 25.67}, -84.);
    // Galvanised railings protect the nooks between the zebra landings.
    auto barrier = [&](Vec3 p, Vec3 q) {
        Front f(p, q);
        for (double y : {.44, .86})
            f.rail(b, y, .067, .0, titanium, 0., 0., .079);
        int n = std::max(2, int(std::round(f.span / 1.65)));
        for (int j = 0; j <= n; j++) {
            Vec3 x = f.p(f.span * (double(j) / n - .5), .0);
            b.tube(x - up * .78, x + up * .98, .071, graphite, 6, true);
            b.tube(x + up * .76, x + up * .858, .076, trim, 6);
        }
    };
    barrier({-21.46, .14, -9.12}, {-15.8, .14, -6.4});
    barrier({-22.71, -.19, 6.42}, {-18.81, -.19, 7.16});
    barrier({-23.85, -.49, 20.89}, {-27.34, -.49, 23.81});
    barrier({22.74, .32, -22.16}, {24.11, .32, -27.82});
    barrier({27.21, -.41, 16.29}, {35.74, -.41, 17.18});
    barrier({5.3, -.48, 27.27}, {6.01, -.48, 31.63});
    // Tall swept masts are separate from the near-side signal lenses,
    // which are driven by the same controller as the cars and walkers.
    auto mast = [&](Vec3 p, Vec3 q) {
        b.tube(p - up * .83, p + up * 9.6, .139, rim, 8, true);
        b.tube(p - up * .71, p + up * .57, .224, graphite, 8, true);
        for (double h : {6.21, 7.48}) {
            b.tube(p + up * h, p + up * h + q, .073, trim, 7);
            b.tube(p + up * (h - 1.1), p + up * h + q * .53, .044, graphite, 6);
        }
        Front board(p, p + q);
        board.sign(b, 0., 6.86, board.span - .16, 1.17, .1, 225);
        auto hook = p + up * 9.64 + q * .41;
        b.tube(p + up * 9.03, hook, .071, titanium, 8, true);
        b.box(hook, .34, .154, .79, trim);
        b.box(hook - up * .091, .296, .112, .694, led);
    };
    mast({-37.2, .05, -10.74}, {4.51, 0, 1.31});
    mast({28.77, -.33, 17.63}, {-1.16, 0, 4.49});
    mast({22.84, .47, -25.82}, {-4.11, 0, -.93});
    mast({-20.15, -.56, 29.03}, {-3.87, 0, -1.43});
}

// The same helpers are used for canted curtain walls and the glazed
// shoulders on the upper floors. A continuous u avoids mirrored suites
// and repeating blinds around a whole curved perimeter.
template <size_t N> using Plan = std::array<Vec3, N>;

template <size_t N> void belt(Builder& b, const Plan<N>& a, const Plan<N>& d, Paint paint) {
    double u = 0.;
    for (size_t j = 0; j < N; ++j) {
        size_t k = (j + 1) % N;
        wall(b, a[j], a[k], d[k], d[j], paint, u);
        u += length(a[k] - a[j]);
    }
}

template <size_t N> void cap(Builder& b, const Plan<N>& a, Vec3 center, Paint paint = gravel) {
    for (size_t i = 0; i < N; ++i)
        b.triangle(center, a[i], a[(i + 1) % N], paint);
}

template <size_t N> void sill(Builder& b, const Plan<N>& a, double w, double h, Paint paint) {
    for (size_t j = 0; j < N; ++j)
        b.beam(a[j], a[(j + 1) % N], w, h, paint);
}

template <size_t N> Plan<N> level(Plan<N> a, double height, double scale = 1., Vec3 center = {}) {
    for (auto& p : a)
        p = p * scale + center + up * height;
    return a;
}

template <int steps = 3> auto corners(double x, double z, double r) {
    Plan<4 * (steps + 1)> plan{};
    for (int j = 0; j < 4; ++j) {
        Vec3 center{(j == 0 || j == 3 ? 1. : -1.) * (x - r), 0, (j < 2 ? -1. : 1.) * (z - r)};
        for (int k = 0; k <= steps; ++k)
            plan[(steps + 1) * j + k] = center + ring((j + double(k) / steps) * tau / 4, r);
    }
    return plan;
}

// Upturned roof paint and landing beacons make the roof legible from
// above. The circular marking and H share a single tangent plane.
void pad(Builder& b, Vec3 center, double size, Paint paint) {
    Vec3 p = center + up * .09;
    b.box(center, size, .13, size, paint);
    for (int j = 0; j < 32; ++j) {
        double a = tau * j / 32, d = tau * (j + 1) / 32;
        b.quad(p + ring(a, size * .367), p + ring(a, size * .393), p + ring(d, size * .393),
               p + ring(d, size * .367), porcelain);
    }
    for (double side : {-1., 1.}) {
        b.panel(p + east * (side * size * .113), south * (size * .185), east * (size * .024), porcelain);
        for (double t : {-1., 1.})
            b.box(center + Vec3{size * .475 * side, .14, size * .475 * t}, .31, .2, .31, led);
    }
    b.panel(p, south * (size * .026), east * (size * .095), porcelain);
}

void aerial(Builder& b, Vec3 p, double h) {
    b.tube(p, p + up * (h * .63), .18, titanium, 6);
    b.tube(p + up * (h * .63), p + up * h, .083, trim, 6);
    b.box(p + up * (h - .17), .32, .31, .32, redLight);
}

// Shibuya Sky's upper open deck sits over a set-back retail and office
// stack. The northeast tower edge kicks out over the station at street level.
void square(Builder& b) {
    constexpr Plan<6> podium{{{-28.7, 0, -36.},
                              {-29.1, 0, 33.3},
                              {30.5, 0, 32.6},
                              {30.5, 0, -16.8},
                              {26.5, 0, -24.8},
                              {15.91, 0, -35.6}}};
    constexpr Plan<6> shoulder{{{-28.8, 0, -36.},
                                {-29., 0, 33.5},
                                {30.4, 0, 32.6},
                                {30.5, 0, -30.9},
                                {29.9, 0, -34.5},
                                {27.6, 0, -35.6}}};
    shell(b, podium, -3., 12.88, glassBlue, titanium);
    belt(b, level(podium, 12.88), level(shoulder, 42.), softBlue);
    shell(b, shoulder, 42., 76., softBlue);
    for (int i = 0; i < 5; ++i)
        sill(b, level(shoulder, 48.27 + i * 5.79), .48, .32, titanium);
    auto plan = corners<2>(25.96, 33.66, 3.17);
    auto from = level(plan, 74.9, 1., east * 3.), to = level(plan, 219.6, 1., east * 3.);
    belt(b, from, to, glassBlue);
    cap(b, to, {3., 219.6, 0.}, concrete);
    for (size_t j = 0; j < plan.size(); ++j) {
        auto k = (j + 1) % plan.size();
        int lines = std::max(1, int(length(plan[j] - plan[k]) / 1.62));
        for (int i = 0; i < lines; ++i) {
            auto p = plan[j] + (plan[k] - plan[j]) * (double(i) / lines) + east * 3.;
            double lift = 4.1 * double((i * 13 + 3) % 7);
            b.beam(p + up * (75. + lift * .62), p + up * (219.54 - lift * .35), .17, .42,
                   (i % 7 == 1 || i % 7 == 5) ? trim : titanium);
        }
    }
    for (auto h : {78., 82., 161.5, 199.3, 216.7, 219.6})
        sill(b, level(plan, h, 1., east * 3.), .55, .44, h > 219 ? led : rim);
    // Broad escalator direct to the exposed roof deck and its safety rail.
    block(b, {-13., 0, 18.}, 13., 23., 219.59, 228.89, ribbon, trim);
    block(b, {20., 0, 19.}, 11., 14., 219.58, 228.2, charcoal, trim);
    b.beam({-17., 220., -9.}, {-17., 228.3, 7.4}, 6.5, .89, graphite);
    for (double x : {-19.8, -14.2})
        b.beam({x, 221., -9.}, {x, 229.52, 7.4}, .17, .23, trim);
    pad(b, {4., 219.63, -8.}, 29., Paint{0x65937d});
    for (int j = 0; j < 2; ++j)
        sill(b, level(plan, 220.1 + j * 1.59, .977, east * 3.), .13, .115, trim);
    for (auto p : plan)
        b.beam(p * .977 + east * 3. + up * 219.6, p * .977 + east * 3. + up * 221.73, .21, .18, bright);
    Front station(podium[1], podium[2]);
    for (int i = -2; i <= 2; ++i)
        station.sign(b, i * 10.94, 9., 9.72, 2.1, .15, 104 + i * 5);
    Front side(podium[4], podium[5]);
    side.sign(b, 0., 11.3, 10.77, 9.7, 1.3, islands);
}

void hikarie(Builder& b) {
    constexpr Plan<5> podium{
        {{-40.5, 0, -20.}, {-39.8, 0, 28.25}, {41.3, 0, 27.28}, {41.4, 0, -28.5}, {27.92, 0, -28.6}}};
    shell(b, podium, -3., 48.7, Paint{0x90908f89, facade});
    Front front(podium[0], podium[1]);
    for (int i = 0; i < 5; ++i)
        front.rail(b, 4.37 + i * 8.64, .78, .52, i == 4 ? warm : rim, 0., 0., 1.4);
    front.sign(b, .0, 31.31, 27.53, 10.6, .956, stereo);
    block(b, {-.4, 0, 1.88}, 85.41, 51.5, 47.98, 52.3, graphite);
    block(b, {-2., 0, 1.06}, 77.47, 44.85, 52.29, 82.73, glassBlue);
    for (int j = 0; j < 7; ++j)
        b.box({-40.74, 55.13 + 4.08 * j, 1.06}, .82, .241, 44.91, titanium);
    block(b, {-2.2, 0, 1.1}, 79., 46., 82.5, 84.98, trim);
    block(b, {4.1, 0, .63}, 61.3, 43.4, 84.88, 174.31, softBlue);
    block(b, {33.7, 0, -1.43}, 11.67, 35.94, 51.1, 181.52, charcoal);
    for (double sign : {-1., 1.}) {
        Vec3 p{4.1, 0, .63 + sign * 21.74};
        for (int j = -9; j <= 9; j++)
            b.beam(p + Vec3{3.07 * j, 85, 0}, p + Vec3{3.07 * j, 176.4, 0}, .37, .29, trim);
        for (double h : {84., 88., 126.6, 171.14, 174.33})
            b.box(p + up * h, 61.6, .55, .74, titanium);
    }
    plant(b, {15.07, 174.27, 4.46}, 17., 24., 6.9);
    pad(b, {-7., 174.38, -.03}, 28.3, Paint{0x637272});
    aerial(b, {19., 181.19, 1.94}, 1.31);
}

// Minato. The Mori JP Tower has four dipped roof edges, rounded corners
// and a subtle waist. Multiple belt heights preserve the curved silhouette
// while lighting and tenant occupancy remain continuous across the bays.
auto petal(double height, double dip = 0.) {
    constexpr Plan<8> arc{{{34.73, 0, 0},
                           {35.49, 0, -13.05},
                           {36.81, 0, -24.6},
                           {35.98, 0, -29.45},
                           {33.77, 0, -33.77},
                           {29.45, 0, -35.98},
                           {24.6, 0, -36.81},
                           {13.05, 0, -35.49}}};
    double scale = 1. - .045 * std::pow((height - 89.) / 235., 2);
    Plan<32> plan{};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 8; ++j) {
            auto v = arc[j] * scale;
            double edge = std::min(v.x, -v.z);
            for (int k = 0; k < i; ++k)
                v = {v.z, 0., -v.x};
            v.y = height - dip * std::max(0., 1. - edge / 25.8);
            plan[i * 8 + j] = v;
        }
    return plan;
}

void moriJP(Builder& b) {
    constexpr Paint blue{0xc4507086, facade};
    constexpr double levels[]{-3., 9.3, 54.1, 143.4, 202.7, 253.6, 308., 325.2};
    for (int i = 0; i < 7; ++i) {
        auto lo = petal(levels[i]), hi = petal(levels[i + 1], i == 6 ? 6.35 : 0.);
        belt(b, lo, hi, i < 1 ? charcoal : (i == 6 ? Paint{0x658797, glass} : blue));
        for (int j = 0; j < 32; j += 8) {
            b.beam(lo[j], hi[j], 1.45, .92, i == 6 ? led : trim);
            for (int n : {2, 6})
                b.beam(lo[j + n], hi[j + n], .37, .49, titanium);
            if (i == 6) {
                auto p = hi[j + 4];
                b.box(p - up * .46, .52, .45, .52, redLight);
                // The illuminated crest sits just under a rounded lip.
                b.beam(p - up * 1.21, hi[j + 5] - up * 1.21, .31, .31, led);
            }
        }
    }
    for (int j = 3; j < 77; ++j) {
        double y = j * 4.03;
        double band = j % 7 == 0 ? .51 : .23;
        auto a = petal(y), d = petal(y + band);
        for (auto* profile : {&a, &d})
            for (auto& p : *profile) {
                p.x *= 1.0031;
                p.z *= 1.0031;
            }
        belt(b, a, d, j % 7 ? rim : titanium);
    }
    auto upper = petal(325.2, 6.35);
    sill(b, upper, .62, .43, soffit);
    cap(b, upper, {0, 319., 0}, graphite);
    pad(b, {6.25, 324.88, -1.}, 28., Paint{0x637379});
    // Flanking service volumes fill the gap beneath the rescue pad.
    block(b, {6.25, 0, -1.}, 27.12, 27.12, 318.5, 324.84, graphite);
    plant(b, {-19., 319., -11.85}, 16., 15., 4.06);
    plant(b, {-19., 319., 11.85}, 16., 15., 4.06);
}

// Two residential towers, with asymmetric rounded balcony returns
// and a crown of pale vertical ribs that conceals rooftop services.
template <bool west> void residence(Builder& b) {
    constexpr double h = west ? 262.82 : 237.2;
    constexpr int storeys = west ? 64 : 58;
    auto plan = corners<4>(west ? 31.40 : 28.9, west ? 20.74 : 20.04, west ? 3.95 : 6.97);
    auto roof = level(plan, h - 2.85);
    belt(b, level(plan, -3.), roof, west ? Paint{0xa56b777f, facade} : Paint{0xc5688995, facade});
    cap(b, roof, {.0, h - 2.85, .0});
    constexpr double step = (h - 11.3) / storeys;
    for (int i = 1; i <= storeys; ++i) {
        double y = 6.6 + i * step;
        auto a = level(plan, y, 1.022), d = level(plan, y + (i > storeys - 16 ? .39 : .69), 1.022);
        belt(b, a, d, i < storeys - 16 ? (west ? Paint{0xb9a796} : rim) : trim);
        if (i % 9 == 1)
            sill(b, a, .73, .29, titanium);
    }
    for (size_t i = 0; i < plan.size(); i += 5) {
        size_t k = (i + plan.size() - 1) % plan.size();
        for (int j = 0; j <= 8; ++j) {
            Vec3 p = (plan[k] + (plan[i] - plan[k]) * (double(j) / 8)) * 1.021;
            if (!j || j == 8) {
                b.beam(p, p + up * h, .92, 1.15, west ? Paint{0xc2bbb2} : titanium);
                b.box(p + up * (h - .44), .55, .41, .55, redLight);
            } else if (west || j % 2)
                b.beam(p + up * (h - 61.9), p + up * (h - 1.1), .348, .42, trim);
        }
    }
    for (double s : {-1., 1.})
        plant(b, {s * 16.9, h - 3., 2.1}, 14., 24., 2.38);
    block(b, {.0, 0., -1.7}, 15.3, 29.07, h - 2.95, h - .145, trim, concrete);
    sill(b, level(plan, h - .4, 1.01), .54, .44, trim);
}

void roppongi(Builder& b) {
    // Four curved wings and the deep vertical seams of the Mori tower.
    auto plan = corners<6>(40., 46.17, 18.51);
    belt(b, level(plan, -4.), level(plan, 206.8), softBlue);
    for (double sign : {-1., 1.}) {
        auto flank = corners<3>(13.54, 24.83, 9.82);
        Vec3 p = east * (sign * 34.98);
        belt(b, level(flank, -3., 1., p), level(flank, 207.18, 1., p), glassBlue);
        cap(b, level(flank, 207.18, 1., p), p + up * 207.18, titanium);
        for (int i = -1; i <= 1; i++) {
            Vec3 v{sign * 48.53, 0., i * 11.07};
            b.beam(v + up * 1.3, v + up * 207.3, .63, 1.37, trim);
            Vec3 w{11.37 * i, 0, sign * 46.16};
            b.beam(w, w + up * 224.9, .63, .87, titanium);
        }
    }
    auto deck = corners<6>(41.4, 46.46, 23.2);
    belt(b, level(plan, 206.8), level(deck, 214.14), rim);
    belt(b, level(deck, 214.14), level(deck, 227.7), glassBlue);
    cap(b, level(deck, 227.7), {.0, 227.7, .0}, rim);
    for (double h : {206.73, 214.16, 223.64, 227.76})
        sill(b, level(deck, h), 1.31, .56, h > 227. ? led : titanium);
    for (int j = 0; j < 4; ++j) {
        Vec3 r = ring(j * tau / 4), t = ring((j + 1) * tau / 4);
        Vec3 a = r * 36.6 + t * 8.61 + up * 206.8, p = (r + t) * 24.6 + up * 237.74;
        Vec3 d = t * 36.6 + r * 8.61 + up * 206.8;
        for (int i = 0; i < 4; ++i) {
            Vec3 tip = p - up * i;
            b.beam(a, tip, .77, .69, trim);
            b.beam(d, tip, .77, .69, trim);
        }
        b.box(p, .6, .44, .6, redLight);
    }
    pad(b, {0., 227.8, .0}, 31., Paint{0x8d6c60});
    for (double z : {-28., 28.})
        plant(b, {0., 227.6, z}, 33., 12., 4.32);
}

void stationTower(Builder& b) {
    // Two connected volumes taper towards one another at different
    // heights. Their exposed edges register the paired hourglass form.
    constexpr double h[]{-2., 31.8, 135.4, 220.7, 265.4};
    block(b, {.0, 0., .0}, 91., 73.9, -3.3, 21.28, bronze);
    for (double side : {-1., 1.}) {
        auto make = [&](double y) {
            double t = (y - 131.) / 134.;
            double w = 18.12 + 2.04 * std::abs(t);
            Vec3 p = east * (side * (w + 3.48));
            return level(corners<1>(w, 22.61 + 5.14 * std::abs(t), 1.15), y, 1., p);
        };
        for (int j = 0; j < 4; ++j) {
            auto lower = make(h[j]), upper = make(h[j + 1]);
            belt(b, lower, upper, j == 3 ? softBlue : (side > 0 ? glassBlue : charcoal));
            for (size_t k = 0; k < upper.size(); k += 2)
                b.beam(lower[k], upper[k], .71, .83, titanium);
            if (j == 3)
                cap(b, upper, {side * 19., 265.4, .0});
        }
        for (double h0 : {33.3, 220.1, 224.1, 251., 265.4})
            sill(b, make(h0), .87, .68, h0 == 265.4 ? led : rim);
        block(b, {side * 18., 0., 0.}, 15.9, 38., 265.38, 265.78, rim, gravel);
        for (double z : {-25., 25.})
            b.box({side * 39., 265.75, z}, .53, .46, .54, redLight);
    }
    block(b, {.0, 0, .0}, 7.07, 40.27, 21., 265.39, glassBlue);
    pad(b, {14., 265.71, 0}, 25., Paint{0x527074});
}

// Shinjuku. Follow the three offset cores seen above the Park Tower
// podium. Each has its own edge columns, glazed hotel floors and open
// steel roof frame. The trusses step down towards the north.
void parkTower(Builder& b) {
    constexpr Paint granite{0x90c3b39c, facade}, cream{0xc8b69c};
    constexpr double peak[]{235., 209., 182.};
    constexpr Vec3 center[]{{13.2, 0., 38.51}, {.0, 0., .0}, {-13.1, 0., -42.31}};
    block(b, {}, 74.36, 127.69, -3.2, 14.2, units);
    for (int k = 0; k < 3; ++k) {
        double top = peak[k] - 12.9;
        Vec3 p = center[k];
        double depth = k == 2 ? 45.44 : 38.55;
        block(b, p, 33.28, depth, 13.98, top, granite);
        block(b, p, 46.48, 21.64, 14.1, top - 1.09, lightRibbon);
        for (int j = 0; j < 4; ++j) {
            Vec3 out = ring(j * tau / 4), right = ring((j + 1) * tau / 4);
            Vec3 face = p + out * (j % 2 ? .5 * depth : 23.22);
            Front f(face - right * 10.66, face + right * 10.66);
            // The outer columns are uninterrupted, above and below the
            // stone sill at every storey. Top-floor rooms have more glass.
            int floors = int((top - 16.) / 4.);
            double rise = (top - 16.) / floors;
            for (int i = 0; i < floors; ++i) {
                double y = 16. + rise * i;
                f.pane(b, 0., y + 1.68, 20.85, 3.34, .16, i > floors - 10 ? smoke : jade);
                f.rail(b, y, i > floors - 10 ? .52 : 1.12, .29, i % 10 ? cream : trim, 21.68, 0., .35);
            }
            for (double x : {-10.61, -5.33, .0, 5.33, 10.61})
                b.beam(f.p(x, 15., .41), f.p(x, top, .41), .29, std::abs(x) > 8 ? .61 : .189, titanium);
            if (j % 2 == 0)
                for (double x : {-13.31, 13.31}) {
                    auto a = f.p(x, 14.16, -3.56);
                    block(b, {a.x, 0, a.z}, 6.2, 5.13, 14., top - 1.15, granite);
                }
            f.rail(b, top - .38, .64, .24, cream, 21.42);
        }
        Vec3 toe = p + up * top;
        Vec3 apex = toe - east * 7.4 + up * 11.95;
        for (int j = 0; j < 4; ++j) {
            Vec3 a = toe + ring(tau * j / 4 + tau / 8, 18.45),
                 d = toe + ring(tau * (j + 1) / 4 + tau / 8, 18.45);
            b.triangle(a, d, apex, j % 2 ? smoke : jade);
            b.beam(a, d, .76, .66, trim);
            for (double t : {.0, .25, .5, .75})
                b.beam(a + (d - a) * t, apex, .32, .37, trim);
            for (double t : {.22, .55, .76})
                b.beam(a + (apex - a) * t, d + (apex - d) * t, .22, .23, titanium);
        }
        aerial(b, apex, .94);
    }
}

void operaCity(Builder& b) {
    constexpr Paint ivory{0xdcdad5};
    constexpr Plan<8> plan{{{-26.8, 0, -17.46},
                            {-26.8, 0, 17.46},
                            {-17.46, 0, 26.8},
                            {17.46, 0, 26.8},
                            {26.8, 0, 17.46},
                            {26.8, 0, -17.46},
                            {17.46, 0, -26.8},
                            {-17.46, 0, -26.8}}};
    shell(b, plan, -2.5, 226., Paint{0xb0e4e3df, facade});
    for (size_t i = 0; i < 8; ++i) {
        Front f(plan[i], plan[(i + 1) % 8]);
        if (i % 2 == 1) {
            f.pane(b, 0., 111.85, f.span, 226., .07, jade);
            for (int j = 1; j <= 54; ++j)
                f.rail(b, 4.14 * j, .44, .085, titanium);
            continue;
        }
        for (double x : {-15.19, 15.19}) {
            f.rail(b, 116.8, 234.9, .311, ivory, 4.63, x, 2.8);
            f.rail(b, 93.31, 154.58, 1.79, porcelain, 1.8, x, .45);
        }
        f.rail(b, 227.61, 12.72, .246, ivory, f.span, 0., 2.41);
        f.rail(b, 222.47, .53, 1.52, trim);
        f.rail(b, 210.89, .47, 1.2, soffit);
        for (int k = -2; k <= 2; k++)
            f.pane(b, 3.4 * k, 212.27, 2.76, 13.95, .449, smoke);
        b.box(f.p(-16., 234.21, .37), .42, .29, .41, redLight);
    }
    plant(b, {0., 225.88, 0.}, 26., 29., 6.13);
}

void mitsui(Builder& b) {
    constexpr Paint girder{0x262d34, steel}, bluish{0xa43c4e59, facade};
    block(b, {}, 56.23, 42.38, -3., 205.4, bluish);
    for (int sign : {-1, 1}) {
        double s = sign;
        block(b, {0., 0., s * 15.1}, 59.8, 15.36, -3., 218.34, bluish);
        Vec3 x = east * s;
        Front f(south * (s * 22.81) - x * 29.84, south * (s * 22.81) + x * 29.84);
        for (int j = 1; j <= 54; ++j)
            f.rail(b, 3.99 * j, j == 53 ? 1.55 : .85, .28, girder, 0., 0., .55);
        for (int i = -9; i <= 9; ++i)
            b.beam(f.p(i * 3.02, .0, .15), f.p(i * 3.02, 217., .15), .18, .24, girder);
        // Pair of exposed black X-braces at the service core on each end.
        Front g(x * 30.13 + south * (s * 7.55), x * 30.13 - south * (s * 7.55));
        g.pane(b, 0., 103.1, 15., 206., -.761, Paint{0x141d24, glass});
        for (int j = 0; j < 6; ++j) {
            double lo = 4.9 + 33.01 * j, hi = lo + 33.;
            g.rail(b, lo, .74, -.1, girder);
            for (int side : {-1, 1}) {
                b.beam(g.p(7.49 * side, lo), g.p(-7.49 * side, hi), .85, 1.13, girder);
                b.beam(g.p(7.55 * side, lo), g.p(7.55 * side, hi), 1.38, .98, girder);
            }
        }
        block(b, {s * 14.7, 0, 0}, 20., 17.81, 205.39, 224.71, graphite, concrete);
        for (int j = 0; j < 3; ++j)
            b.tube({s * (7.8 + j * 6.4), 224.6, .0}, {s * (7.8 + j * 6.4), 224.89, .0}, 2.51, rim, 10, true);
        b.box({s * 22.8, 224.89, -6.8}, .44, .23, .44, redLight);
    }
}

void sumitomo(Builder& b) {
    constexpr Plan<6> plan{{{-8.3, 0, -29.4},
                            {-34.3, 0, 12.7},
                            {-25.5, 0, 29.5},
                            {24.2, 0, 29.5},
                            {34.3, 0, 14.4},
                            {10.9, 0, -29.4}}};
    // The open triangular atrium, glass skirt and three roof houses
    // distinguish this tower from the nearby square office buildings.
    auto edge = level(plan, -2.3, 1.37);
    auto lip = level(plan, 14.7, 1.01);
    belt(b, edge, lip, softBlue);
    for (size_t i = 0; i < plan.size(); ++i) {
        size_t k = (i + 1) % plan.size();
        for (int j = 0; j < 12; ++j) {
            double t = j / 12.;
            b.beam(edge[i] + (edge[k] - edge[i]) * t, lip[i] + (lip[k] - lip[i]) * t, .18, .16, titanium);
        }
    }
    auto outer = level(plan, 200.1), inner = level(plan, 200.1, .284);
    belt(b, level(plan, 14.66), outer, Paint{0x90d9d7cd, facade});
    for (size_t i = 0; i < plan.size(); ++i) {
        size_t k = (i + 1) % plan.size();
        b.quad(outer[i], outer[k], inner[k], inner[i], concrete);
        b.quad(inner[k], inner[i], level(plan, 14., .284)[i], level(plan, 14., .284)[k], graphite);
        auto a = plan[i], d = plan[k];
        Front f(a, d);
        for (double x = -.48 * f.span; x <= .5 * f.span; x += 1.89)
            b.beam(f.p(x, 14.5, .12), f.p(x, 200.35, .12), .42, .32, trim);
        if (i % 2) {
            auto p = (a + d) * .291 + up * 200.;
            auto v = unit(a - d);
            b.beam(p - v * 7.31 + up * 5., p + v * 7.31 + up * 5., 12.38, 10., trim);
            b.box(p + up * 10.22, .4, .34, .4, redLight);
        }
    }
}

void centerBuilding(Builder& b) {
    constexpr Paint terracotta{0x9096776e, facade}, clay{0x997e76};
    constexpr Plan<8> octagon{{{-30.1, 0, -16.},
                               {-30.1, 0, 16.},
                               {-25.6, 0, 20.9},
                               {25.6, 0, 20.9},
                               {30.1, 0, 16.},
                               {30.1, 0, -16.},
                               {25.6, 0, -20.9},
                               {-25.6, 0, -20.9}}};
    shell(b, octagon, -2.4, 217.2, terracotta);
    for (size_t j = 0; j < 8; ++j) {
        Front f(octagon[j], octagon[(j + 1) % 8]);
        for (int h = 0; h < 3; ++h)
            f.rail(b, 54.8 * (h + 1), 3.61, .22, Paint{0x9e7769}, 0., 0., .63);
        if (j % 2) {
            f.rail(b, 108., 218.1, .24, clay, 0., 0., .7);
            continue;
        }
        int n = int(f.span / 2.72 + .5);
        for (int i = 0; i <= n; ++i) {
            auto p = f.p(f.span * (double(i) / n - .5), .0, .68);
            b.beam(p, p + up * 217.6, 1.22, .56, clay);
        }
        f.rail(b, 215.1, 4.38, .24, clay);
    }
    for (double x : {-18.7, 18.7}) {
        block(b, {x, 0., 0.}, 13.68, 10.3, 217.05, 222.64, rim);
        b.box({x, 222.7, 0.}, .34, .33, .34, redLight);
    }
    plant(b, {.0, 217., -7.99}, 16., 13., 4.26);
}

// Sumida. Follow the three 68 m sides of the Skytree footprint, then
// transition continuously to circular cross-sections by the 315 m ring.
auto towerPlan(double y) {
    Plan<24> result;
    double h = std::clamp(y / 315., 0., 1.);
    for (int j = 0; j < 24; ++j) {
        double a = tau / 4 + tau * (j / 8) / 3;
        double section = (j % 8) / 8.;
        auto bottom =
            ring(a, 68. / std::sqrt(3.)) * (1. - section) + ring(a + tau / 3, 68. / std::sqrt(3.)) * section;
        double round = 1. - (1. - h) * (1. - h);
        double upperRadius = 15.03 - .032 * std::max(0., y - 315.);
        auto upper = ring(tau / 4 + j * tau / 24, upperRadius + 4.41 * (1. - h));
        result[j] = bottom * (1. - round) + upper * round + up * y;
    }
    return result;
}

template <size_t N = 48> Plan<N> hoop(double h, double r) {
    Plan<N> plan{};
    for (size_t i = 0; i < N; ++i)
        plan[i] = ring(tau * i / N, r) + up * h;
    return plan;
}

void truss(Builder& b, double low, double high, int frames) {
    for (int i = 0; i < frames; ++i) {
        double a = low + (high - low) * i / frames, h = low + (high - low) * (i + 1) / frames;
        auto row = towerPlan(a), next = towerPlan(h);
        for (int j = 0; j < 24; ++j) {
            int k = (j + 1) % 24;
            double radius = j % 8 == 0 ? .86 : (j % 4 == 0 ? .55 : .374);
            double taper = 1. - .49 * h / 460.;
            b.tube(row[j], next[j], radius * taper, j % 4 == 0 ? Paint{0x40c4e3fd} : Paint{0x4094abb9}, 6);
            if (i % 2 == 0)
                b.tube(row[j], row[k], .283 * taper, trim, 5);
            // Staggered diagonals form diamonds rather than solid bands.
            int shift = (i % 2 ? 22 : 2);
            b.tube(row[j], next[(j + shift) % 24], .256 * taper, Paint{0x40b6d3e8}, 5);
            if (i % 4 == 0 && j % 4 == 0) {
                b.tube(up * a + ring(tau / 4 + j * tau / 24, 5.45), row[j], .36 * taper, titanium, 5);
                if (j % 8 == 0)
                    b.box(row[j], .615, .48, .615, redLight);
            }
        }
    }
}

void skytree(Builder& b) {
    // The three outward feet join at 50 m. Separate corner columns and
    // diagonal members leave the opening between each pair unobstructed.
    auto foot = towerPlan(-2.), row = towerPlan(50.);
    for (int i = 0; i < 24; i += 8) {
        Vec3 root = foot[i];
        for (int j = -4; j <= 4; ++j) {
            auto p = root + (foot[(i + 24 + j) % 24] - root) * .184;
            auto d = row[(i + 24 + j) % 24];
            b.tube(p, d, j % 2 ? .63 : 1.15, whiteSteel, 8);
            if (j < 4) {
                auto edge = row[(i + 25 + j) % 24];
                for (int k = 1; k < 5; ++k) {
                    b.tube(p + (d - p) * (.2 * k), p + (edge - p) * (.2 * k), .29, trim, 6);
                    b.tube(p + (d - p) * (.2 * k), p + (edge - p) * (.2 * (k + 1)), .29, trim, 6);
                }
            }
        }
    }
    // The pale blue Iki illumination is recessed behind the outer lattice.
    b.tube({0, -3., 0}, {0, 375., 0}, 4., concrete, 24, true);
    b.tube({0, 15., 0}, {0, 318., 0}, 6.7, Paint{0x28567a, lamp}, 24);
    for (int i = 0; i < 6; ++i) {
        auto p = ring(i * tau / 6, 6.77);
        b.tube(p, p + up * 307.2, 1.07, titanium, 7);
    }
    truss(b, 50., 315., 23);
    truss(b, 356., 438., 9);
    b.tube({0, 349., 0}, {0, 445., 0}, 4.5, Paint{0x2f577c, lamp}, 16);

    auto band = [&](double low, double high, double r, double topRadius, Paint color) {
        belt(b, hoop(low, r), hoop(high, topRadius), color);
    };
    auto rimLight = [&](double y, double r, Paint p) { band(y - .29, y + .29, r, r, p); };
    // Tembo Deck. The outer wall flares out under its three public
    // levels, broken by the service floors and paired observation rims.
    band(304., 334., 15.37, 21.43, Paint{0x4082afca});
    for (int j = 0; j < 6; ++j)
        rimLight(308. + j * 4.27, 16.57 + j * .87, j == 4 ? led : rim);
    band(333.85, 353.4, 21.41, 26.63, jade);
    for (int j = 0; j < 4; ++j)
        rimLight(335. + 5.31 * j, 22.13 + 1.42 * j, j == 3 ? led : trim);
    for (int i = 0; i < 72; ++i) {
        double a = tau * i / 72;
        b.tube(ring(a, 21.44) + up * 334., ring(a, 26.68) + up * 353.4, .148, i % 6 ? trim : led, 5);
    }
    band(353.4, 356., 26.63, 24.8, Paint{0x40e8ebef});
    cap(b, hoop(356., 24.8), up * 356., titanium);
    rimLight(353.4, 26.8, warm);
    band(356., 366.6, 19.94, 18.2, Paint{0x40e0e2e1});
    for (int j = 0; j < 4; ++j)
        rimLight(357.3 + j * 2.48, 20.1 - .397 * j, rim);
    cap(b, hoop(366.6, 18.2), up * 366.6, rim);

    // Tembo Galleria. Visitors spiral from 445 to 451.2 m. The outside
    // gallery floats above the narrow collar on its own pair of rails.
    band(423.7, 438., 11.64, 16.92, Paint{0x40bfd2e3});
    band(438., 453.7, 16.92, 17.16, smoke);
    rimLight(438., 17.16, led);
    auto ramp = [](int i, double delta) {
        return ring(tau * i / 72, 17.54) + up * (445. + 6.2 * i / 72 + delta);
    };
    for (int i = 0; i < 72; ++i) {
        auto a = ramp(i, 0), c = ramp(i + 1, 0), d = ramp(i + 1, 2.78), e = ramp(i, 2.78);
        b.quad(a, c, d, e, jade);
        b.tube(a, c, .226, led, 6);
        b.tube(e, d, .232, trim, 6);
        b.tube(a, e, .115, titanium, 5);
    }
    band(453.64, 463.7, 17.18, 15.66, Paint{0x40b5cede});
    cap(b, hoop(463.7, 15.66), up * 463.7);
    for (int j = 0; j < 4; ++j)
        rimLight(455. + j * 2.51, 17.32 - .38 * j, j == 0 ? neon : titanium);

    // Trussed neck and the much narrower upper antenna. The tip is the
    // actual highest point, including the half-height of the last beacon.
    b.tube(up * 461., up * 495., 7.4, Paint{0x40dae0df}, 16, true);
    for (int i = 0; i < 10; ++i) {
        auto r = ring(tau * i / 10);
        b.tube(up * 463. + r * 12.21, up * 497. + r * 7.54, .393, trim, 6);
        b.tube(up * 463. + r * 12.21, up * 497. + ring(tau * (i + 2) / 10, 7.54), .23, titanium, 6);
    }
    b.tube(up * 495., up * 633.4, 1.85, trim, 12, true);
    for (int k = 0; k < 11; ++k) {
        double h = 495. + 12. * k, r = k < 3 ? 6.87 : (k < 7 ? 4.26 : 3.17);
        b.tube(up * h, up * (h + 9.84), r, Paint{0x40e1e8ee}, 16, true);
        b.tube(up * (h + 9.84), up * (h + 10.8), r + .21, k % 3 == 0 ? led : rim, 16, true);
        for (int j = 0; j < 6; ++j) {
            auto p = ring(j * tau / 6, r);
            b.tube(up * h + p, up * (h + 9.84) + p, .21, rim, 5);
        }
        if (k % 3 == 0)
            b.box({r, h + 9.36, 0}, .84, .81, .83, redLight);
    }
    b.box({.0, 633.57, .0}, 1., .86, 1., redLight);
}

void asahi(Builder& b) {
    // Bit 27 opts glass and smooth relief into the same gilded reflection
    // in objects.frag. Other glass keeps its neutral sky reflection.
    constexpr Paint goldGlass{0x08d4ac5f, glass}, amber{0xc39952, steel};
    constexpr Plan<5> base{
        {{-19.38, 0, -19.31}, {-19.3, 0, 19.51}, {7.12, 0, 19.37}, {19.39, 0, 7.3}, {19.2, 0, -19.23}}};
    shell(b, base, -2.1, 86., goldGlass, black);
    for (int i = 0; i < 5; ++i) {
        Front f(base[i], base[(i + 1) % 5]);
        for (int j = 1; j <= 20; ++j) {
            double h = 4.13 * j;
            f.rail(b, h, .119, .132, amber);
            f.rail(b, h + .29, .051, .15, j % 5 ? titanium : soffit);
        }
        int count = int(std::ceil(f.span / 2.37));
        for (int j = 0; j <= count; ++j) {
            double x = f.span * (double(j) / count - .5);
            b.beam(f.p(x, 2., .097), f.p(x, 86., .097), .068, .073, amber);
        }
        f.rail(b, 85.5, 1.46, .15, graphite);
        // Two white scalloped storeys form the crest over the amber glass.
        int bays = std::max(2, int(std::round(f.span / 5.8)));
        for (int j = 0; j < bays; ++j) {
            double w = f.span / bays;
            double x = w * (j + .5) - .5 * f.span;
            for (int k = 0; k < 2; k++) {
                double y = 86. + 4.67 * k;
                Vec3 left = f.p(x - .49 * w, y, .04), right = f.p(x + .49 * w, y, .04);
                Vec3 back = f.p(x, y + .23, 1.79), peak = f.p(x, y + 5.44, 1.88);
                b.quad(left, back, peak, left + up * 4.83, softBlue);
                b.quad(back, right, right + up * 4.83, peak, trim);
                b.triangle(left + up * 4.83, peak, right + up * 4.83, porcelain);
                b.beam(left, back, .174, .14, bright);
                b.beam(right, back, .174, .14, bright);
            }
        }
    }
    shell(b, base, 85.93, 95.27, titanium);
    block(b, {0., 0., .0}, 20.7, 20.7, 95.2, 97.72, concrete);
    pad(b, {0., 97.77, .0}, 20.34, Paint{0x9c9990});
}

void flameHall(Builder& b) {
    auto podium = corners<1>(10.6, 15.76, .46);
    auto rimPlan = corners<1>(12.18, 18.89, .54);
    belt(b, level(podium, -2.), level(rimPlan, 27.82), Paint{0x191818, glass});
    cap(b, level(rimPlan, 27.82), up * 27.82, black);
    sill(b, level(rimPlan, 27.81), .263, .42, graphite);
    for (int i = -2; i <= 2; i++) {
        b.beam({-10.77, .0, 5.9 * i}, {-12.34, 27.65, 7.11 * i}, .182, .181, graphite);
        for (int k = 0; k < 4; ++k)
            b.box({-11.32 - .286 * k, 6.37 + 5.84 * k, (5.9 + .298 * k) * i}, .19, .34, .29, trim);
    }
    // Section through the gilded 44 m Flame. An elliptical head flows
    // into a swept tip. The normals follow both the curve and taper.
    struct Section {
        double z, y, w, h;
    };
    constexpr Section profile[]{
        {-16.4, 35.5, .18, .19},    {-15.4, 35.2, 3.32, 3.91},  {-13.3, 35.04, 5.32, 5.62},
        {-10., 34.83, 6.81, 6.91},  {-5.4, 34.64, 7.05, 7.06},  {-.51, 34.33, 6.78, 6.51},
        {4.31, 34.07, 5.92, 5.46},  {9.62, 34.67, 4.94, 4.36},  {14.82, 35.4, 4.18, 3.47},
        {19.73, 37.06, 3.07, 2.39}, {23.35, 39.53, 1.85, 1.46}, {25.72, 41.74, .773, .63},
        {27.6, 44.39, .023, .019}};
    constexpr int sides = 48, end = int(std::size(profile)) - 1;
    auto point = [&](int i, int j) {
        auto s = profile[i];
        double a = tau * j / sides;
        return Vec3{s.w * std::cos(a), s.y + s.h * std::sin(a), s.z};
    };
    auto& mesh = b.meshes.back();
    uint32_t first = uint32_t(mesh.vertices.size());
    for (int i = 0; i <= end; ++i)
        for (int j = 0; j < sides; ++j) {
            auto u = point(i, j + 1) - point(i, j - 1);
            auto v = point(std::min(end, i + 1), j) - point(std::max(0, i - 1), j);
            b.vertex(point(i, j), unit(cross(u, v)), i, j, Paint{0x58ffc956});
            if (i == end)
                continue;
            uint32_t a = first + uint32_t(i * sides + j), d = first + uint32_t(i * sides + (j + 1) % sides);
            mesh.indices.insert(mesh.indices.end(), {a, d, d + sides, a, d + sides, a + sides});
        }
}

// Thirty floors of River Pier housing. The balcony ends step back at
// each corner, with dark bands of bronze-toned railings across the middle.
void riverPier(Builder& b) {
    constexpr Paint sand{0xe6e3d8}, ceramic{0xd6d4cb}, brass{0x9f7852, steel};
    constexpr Plan<12> outline{{{-19.1, 0, -13.6},
                                {-19.1, 0, 13.6},
                                {-13.6, 0, 13.6},
                                {-13.6, 0, 19.07},
                                {13.6, 0, 19.07},
                                {13.6, 0, 13.6},
                                {19.1, 0, 13.6},
                                {19.1, 0, -13.6},
                                {13.6, 0, -13.6},
                                {13.6, 0, -19.07},
                                {-13.6, 0, -19.07},
                                {-13.6, 0, -13.6}}};
    belt(b, level(outline, -2.5), level(outline, 7.02), graphite);
    belt(b, level(outline, 7.), level(outline, 92.85), Paint{0x91837a70, facade});
    cap(b, level(outline, 92.85), up * 92.85);
    for (int floor = 0; floor < 28; ++floor) {
        double y = 7.04 + floor * 3.065;
        auto a = level(outline, y, 1.062), d = level(outline, y + .39, 1.062);
        belt(b, a, d, ceramic);
        auto inner = level(outline, y + .39);
        for (int j = 0; j < 12; ++j) {
            int k = (j + 1) % 12;
            b.quad(d[j], d[k], inner[k], inner[j], concrete);
            Front f(a[j], a[k]);
            if (j % 3 != 0) {
                f.pane(b, .0, .85, f.span, .98, 0., ceramic);
                continue;
            }
            f.pane(b, .0, .82, 17.2, .81, .048, smoke);
            f.rail(b, 1.264, .138, .077, brass, 17.45);
            for (double side : {-1., 1.})
                f.pane(b, side * 11.46, .83, 5.92, .94, .015, sand);
            double center = (floor % 3 - 1) * 3.46;
            if ((floor + 3 * j) % 5 == 0) {
                f.pane(b, center, 1.95, 2.89, 2.35, -1.01, Paint{0xf1c694, litOffice});
                f.pane(b, center + .31, 1.34, 1.47, .89, .153, porcelain);
            }
        }
    }
    sill(b, level(outline, 92.67, 1.061), .45, .61, sand);
    block(b, {}, 21.3, 18.9, 92.84, 98.73, ceramic, concrete);
    plant(b, {0., 92.84, 14.1}, 12., 4., 2.67);
    aerial(b, {9., 98.73, -7.91}, 2.17);
}

constexpr Sight sites[]{
    {"QFRONT", "Tokyo", {35.6598683, 139.7003508, 46.01}, 16.75, 11.75, 16.4, 12, qfront},
    {"Shibuya Ekimae Building", "Tokyo", {35.659793, 139.699867, 35.}, 19.9, 15.3, 0., 16, stationWest},
    {"Shibuya Center Gai", "Tokyo", {35.659811, 139.699613, 39.74}, 10., 12., 0., 27, westHub},
    {"Shibuya Dogenzaka Frontage", "Tokyo", {35.659204, 139.69991, 38.64}, 12., 18., 0., 23, shoppingGate},
    {"MAGNET by SHIBUYA109", "Tokyo", {35.659850, 139.700971, 40.21}, 11., 21., 0., 25, magnet},
    {"SHIBUYA109", "Tokyo", {35.659647, 139.698745, 43.}, 21., 15., 0., 31, fashionTower},
    {"Shibuya Scramble Crossing", "Tokyo", {35.659533, 139.700521, 10.22}, 35., 27., 0., 3., scramble},
    {"Shibuya Scramble Square", "Tokyo", {35.658355, 139.702220, 229.7}, 29., 34., -21.7, 90, square},
    {"Shibuya Hikarie", "Tokyo", {35.659012, 139.703501, 182.5}, 40.6, 26.9, -19.6, 55, hikarie},
    {"Azabudai Hills Mori JP Tower", "Tokyo", {35.6608518, 139.7406574, 325.2}, 34.8, 35.9, 25., 75, moriJP},
    {"Azabudai Hills Residence A",
     "Tokyo",
     {35.6621964, 139.7402875, 237.2},
     28.9,
     20.6,
     34.6,
     62,
     residence<false>},
    {"Azabudai Hills Residence B",
     "Tokyo",
     {35.662585, 139.739019, 262.82},
     31.9,
     20.8,
     36.3,
     62,
     residence<true>},
    {"Roppongi Hills Mori Tower", "Tokyo", {35.6604557, 139.729276, 238.}, 50., 46.8, -31.4, 71, roppongi},
    {"Toranomon Hills Station Tower",
     "Tokyo",
     {35.6675451, 139.7469071, 266.},
     51.,
     37.6,
     23.5,
     72,
     stationTower},
    {"Shinjuku Park Tower", "Tokyo", {35.685461, 139.690760, 235.}, 36.7, 63.8, -11., 78, parkTower},
    {"Tokyo Opera City Tower", "Tokyo", {35.6828907, 139.6868947, 234.37}, 28.2, 28.2, 52.2, 50, operaCity},
    {"Shinjuku Mitsui Building", "Tokyo", {35.6919098, 139.6939033, 225.}, 30., 23., -11.4, 42, mitsui},
    {"Shinjuku Sumitomo Building", "Tokyo", {35.691322, 139.692666, 210.}, 34.4, 29.6, 47., 61, sumitomo},
    {"Shinjuku Center Building",
     "Tokyo",
     {35.691708, 139.695466, 222.8},
     31.1,
     22.1,
     -11.4,
     64,
     centerBuilding},
    {"Tokyo Skytree", "Tokyo", {35.7100465, 139.8107166, 634.}, 35., 39., -6.7, 27, skytree},
    {"Asahi Group Headquarters", "Tokyo", {35.710107, 139.800708, 98.}, 19.49, 19.33, 34.9, 32, asahi},
    {"Asahi Group Hall", "Tokyo", {35.709835, 139.800321, 44.4}, 12.39, 18.61, 34.9, 16, flameHall},
    {"River Pier Azumabashi Life Tower",
     "Tokyo",
     {35.709542, 139.800958, 100.9},
     21.7,
     20.7,
     -10.4,
     40,
     riverPier},
};
} // namespace
std::span<const Sight> tokyoLandmarks() {
    return sites;
}

// Derive the street lights from actual billboard positions. Reconstruct
// the signs once, on first use in this district.
// Drawn meshes retain neither a second vertex buffer nor a list per frame.
std::span<const TokyoDisplay> tokyoDisplays() {
    static const auto displays = [] {
        std::vector<TokyoDisplay> list;
        auto all = cityLandmarks();
        for (size_t i = 0; i < all.size(); ++i) {
            auto& site = all[i];
            if (site.city != "Tokyo" || std::abs(site.at.lat - 35.6595) > .001 ||
                std::abs(site.at.lon - 139.7005) > .002)
                continue;
            auto mesh = makeLandmark(site);
            if (site.build == scramble) {
                for (auto& v : mesh.lights)
                    list.push_back({i, v.point, up, 1.2f, 12.8f, 7.f, true});
            }
            auto& vertices = mesh.vertices;
            for (size_t k = 0; k + 3 < vertices.size(); ++k) {
                auto& a = vertices[k];
                if (a.material != displayBoard)
                    continue;
                auto& right = vertices[k + 1];
                auto& d = vertices[k + 2];
                // One source at the centre of a continuous curved screen.
                k += 3;
                if (a.u > 0 || right.u <= 0)
                    continue;
                uint32_t id = a.color >> 24;
                float width = float(a.color & 4095) * .01f, height = float((a.color >> 12) & 4095) * .01f;
                Vec3 p{.5 * (a.x + d.x), .5 * (a.y + d.y), .5 * (a.z + d.z)};
                if (p.y > 38 || width * height < 3.6f || id >= 224)
                    continue;
                uint32_t palette = id >= 128 ? ((id - 128) * 16381u * 0x9e3779b9u) >> 29 : id >> 4;
                float power = std::clamp(width * height * .091f, .79f, 9.8f);
                list.push_back({i, p, {a.nx, 0, a.nz}, std::min(8.f, width * .59f), power, float(palette)});
            }
        }
        return list;
    }();
    return displays;
}
} // namespace frog
