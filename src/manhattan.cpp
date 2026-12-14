#include "city_landmarks.hpp"
#include <algorithm>
#include <array>

namespace frog {
void libertyIsland(architecture::Builder&);
namespace {
using namespace architecture;

// Matched by landmark_panels.glsl. Keep apartment and curtain flags in the
// conventional slots so the reflected pass can share the occupancy model.
enum Skin : uint32_t { Brick, Piers, Ribbon, Grid, Vision, Plant, Bronze, Clear };
constexpr Paint skin(uint32_t rgb, Skin kind, bool home = false) {
    return {rgb | 0x80000000u | (uint32_t(kind) << 28) | (kind >= Vision || kind == Ribbon ? 1u << 26 : 0u) |
                (home ? 1u << 24 : 0u),
            facade};
}

constexpr Paint pale{0xd3d0c8, steel}, ledge{0xb9b3a5},
    limestone = skin(0xc8bcaa, Piers), darkStone = skin(0x837965, Piers), nickel{0xb5bcc1, steel},
    black{0x36383b, steel}, light{0xfff4c9, lamp}, frame{0x89959f, steel}, glassEdge{0x92a4aa, glass},
    flashing{0xa9a59b}, vents = skin(0x596369, Plant), slab{0x686867}, ceramic{0xcfcbc2}, granite{0x908474},
    copper{0x637f74, steel}, flashingCopper{0x517060, steel}, curtain = skin(0x547084, Vision),
    smoke = skin(0x364853, Vision), reflective = skin(0x687f8f, Clear), softWhite{0x9d8965, lamp};

struct Plan {
    double w, d, x{}, z{};
    Plan inset(double drop) const { return {w - 2. * drop, d - 2. * drop, x, z}; }
    std::array<Vec3, 4> corners(double level, double slopeX = 0, double slopeZ = 0) const {
        auto at = [&](double i, double j) {
            return Vec3{x + w * i, level + slopeX * w * i + slopeZ * d * j, z + d * j};
        };
        return {at(-.5, -.5), at(-.5, .5), at(.5, .5), at(.5, -.5)};
    }
};

// Absolute local floor heights keep courses and windows aligned across
// adjacent returns. The azimuth of the sill defines the horizontal axis.
void wall(Builder& b, Vec3 a, Vec3 c, Vec3 d, Vec3 e, Paint paint, double phase = 0.) {
    auto n = unit(cross(c - a, e - a)), t = unit(Vec3{c.x - a.x, 0., c.z - a.z});
    auto& mesh = b.meshes.back();
    auto first = uint32_t(mesh.vertices.size());
    for (auto p : {a, c, d, e})
        b.vertex(p, n, dot(p - a, t) + phase, p.y, paint);
    mesh.indices.insert(mesh.indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
}

void shaft(Builder& b, Plan p, double y0, double y1, Paint paint, Paint top = slab, double slopeX = 0.,
           double slopeZ = 0.) {
    auto bottom = p.corners(y0), roof = p.corners(y1, slopeX, slopeZ);
    for (int i = 0; i < 4; ++i) {
        int j = (i + 1) % 4;
        wall(b, bottom[i], bottom[j], roof[j], roof[i], paint);
    }
    b.quad(roof[0], roof[1], roof[2], roof[3], top);
}

void slabAt(Builder& b, Plan p, double y, double thickness, Paint paint) {
    b.box({p.x, y, p.z}, p.w, thickness, p.d, paint);
}
void machineRoom(Builder& b, Plan p, double y, double h) {
    shaft(b, p, y - .24, y + h, vents, flashing);
    for (int s : {-1, 1}) {
        Vec3 fan{p.x + s * .232 * p.w, y + h, p.z};
        double r = std::min(p.w * .167, p.d * .37);
        b.tube(fan, fan + up * .52, r, frame, 12, true);
        b.tube(fan + up * .52, fan + up * .61, .89 * r, black, 12, true);
    }
}

// Place piers on the four elevations of a plan, leaving the corners clear
// when one wing has to meet a second wing of a larger complex.
void fins(Builder& b, Plan p, double low, double high, int along, int across, double width, double depth,
          Paint paint) {
    auto edges = p.corners((low + high) * .5);
    for (int i = 0; i < 4; ++i) {
        int count = (i % 2) ? along : across;
        for (int j = 1; j < count; ++j) {
            auto pos = edges[i] + (edges[(i + 1) % 4] - edges[i]) * (double(j) / count);
            b.box(pos, i % 2 ? width : depth, high - low, i % 2 ? depth : width, paint);
        }
    }
}
void corners(Builder& b, Plan p, double low, double high, double width, Paint paint) {
    for (auto a : p.corners((low + high) * .5))
        b.box(a, width, high - low, width, paint);
}

void band(Builder& b, double y, double radius, double width, Paint p, int n = 24) {
    for (int i = 0; i < n; ++i)
        b.beam(ring(i * 2. * pi / n, radius) + up * y, ring((i + 1) * 2. * pi / n, radius) + up * y, width,
               width, p);
}

void trade(Builder& b) {
    constexpr Paint blue = skin(0x5c7790, Clear);
    b.taper({0, -6, 0}, {0, 17, 0}, 58, 58, 65, 65, glassEdge);
    shaft(b, {65, 65}, 17, 56, smoke);
    // Eight interlocking triangles. Four nearly vanish at the rotated crown
    // and the other four pinch out at the top of the security podium.
    constexpr double a = 32.5, r = 32.33;
    for (int i = 0; i < 4; ++i) {
        auto n = ring(i * pi / 2), t = ring((i + 1) * pi / 2);
        auto corner = (n + t) * a + up * 56.;
        auto pt = n * r + up * 417.;
        auto next = t * r + up * 417.;
        auto l = (n - t) * a + up * 56.;
        auto triangle = [&](Vec3 x, Vec3 y, Vec3 z) {
            auto normal = unit(cross(y - x, z - x));
            if (dot(normal, x - up * 56.) < 0) {
                std::swap(x, y);
                normal = normal * (-1);
            }
            auto tangent = unit(cross(up, normal));
            auto& mesh = b.meshes.back();
            uint32_t index = uint32_t(mesh.vertices.size());
            for (Vec3 p : {x, y, z})
                b.vertex(p, normal, dot(tangent, p) + 32., p.y, blue);
            mesh.indices.insert(mesh.indices.end(), {index, index + 1, index + 2});
        };
        triangle(l, corner, pt);
        triangle(pt, next, corner);
        b.beam(corner, pt, .52, .58, pale);
        b.beam(corner, next, .52, .58, pale);
        b.beam(pt, next, .9, 1.2, pale);
        b.triangle(pt, next, up * 417., nickel);
        // Recessed air intakes are broad dark bands at mechanical floors.
        for (auto [y, h] : std::array<std::array<double, 2>, 5>{
                 {{60., 3.1}, {183., 2.8}, {271., 2.23}, {359., 5.6}, {382., 2.2}}}) {
            double d = (y - 56.) / (417. - 56.);
            auto p = corner * (1. - d) + pt * d;
            b.beam(p, l * (1. - d) + pt * d, .38, h, iron);
            b.beam(p, corner * (1. - d) + next * d, .38, h, iron);
        }
        for (int j = -25; j <= 25; ++j)
            b.beam(n * 32.57 + t * (j * 1.28) + up * 17, n * 32.57 + t * (j * 1.28) + up * 56, .22, .37,
                   nickel);
        b.box(n * 31.6 + up * 7., i % 2 ? 19. : 1.6, 14., i % 2 ? 1.6 : 19., smoke);
        b.box(n * 33.6 + up * 9.3, i % 2 ? 20. : 7., .48, i % 2 ? 7. : 20., nickel);
    }
    // Open lattice below the communications mast and three circular decks.
    b.tube(up * 417., up * 436., 5., iron, 24, true);
    for (int i = 0; i < 16; ++i) {
        auto end = ring(pi * i / 8, 21.);
        b.beam(end + up * 417., end + up * 432., .49, .49, nickel);
        b.beam(end + up * 430., up * 421., .46, .46, iron);
        if (!(i & 1))
            b.tube(end + up * 431., up * 488., .103, iron, 5);
    }
    for (double y : {419., 425., 431.}) {
        band(b, y, 21., 1.8, iron);
        band(b, y + .73, 21.93, .31, softWhite);
    }
    b.tube(up * 431., up * 505., 1.76, iron, 12, true);
    b.tube(up * 505., up * 541., 1.02, iron, 10, true);
    for (int i = 0; i < 12; ++i) {
        auto y = 438. + i * 6.8;
        b.tube(up * y, up * (y + 1.34), i < 10 ? 2.35 : 1.32, black, 12, true);
    }
    // Mount luminaires outside the opaque mast and its clamping rings.
    for (int i = 0; i < 6; ++i) {
        Vec3 n = ring(2 * pi * i / 6, 1.83);
        b.beam(n + up * 436., n + up * 497., .34, .38, {0x59b6cf, lamp});
    }
    for (int i = 0; i < 12; ++i) {
        double y = 438. + i * 6.8;
        band(b, y + 1.16, i < 10 ? 2.40 : 1.37, .29, {0xabd8f4, lamp});
    }
    b.box(up * 541., .62, .60, .62, redLight);
}

// General convex plan with an optional raked roof. Vertices run around
// the outer surface, counter-clockwise seen from above.
void prism(Builder& b, std::span<const Vec3> plan, double low, double high, Paint face, Paint roof = slab,
           double slopeX = 0., double slopeZ = 0.) {
    double offset = 0.;
    auto crest = [&](Vec3 p) { return p + up * (high + slopeX * p.x + slopeZ * p.z); };
    for (size_t i = 0; i < plan.size(); ++i) {
        auto a = plan[i], c = plan[(i + 1) % plan.size()];
        wall(b, a + up * low, c + up * low, crest(c), crest(a), face, offset);
        if (i && i + 1 < plan.size())
            b.triangle(crest(plan[0]), crest(a), crest(c), roof);
        offset += length(c - a);
    }
}

// Four towers of the World Financial Center. Their lanterns have different
// silhouettes viewed from the opposite bank. Recess the corners
// and express the horizontal bands where the terraces step in.
void financial(Builder& b, int number, Plan podium, Plan base, double shoulder, double lip) {
    constexpr auto rose = skin(0x958882, Ribbon), spandrel = skin(0x817c72, Ribbon);
    constexpr Paint edge{0xbfa89a}, reveal{0x63575a}, top{0x534e4a};
    auto course = [&](Plan section, double y0, double y1, Paint wallPaint) {
        shaft(b, section, y0, y1, wallPaint, top);
        slabAt(b, section.inset(-.14), y1 - .6, 1.22, edge);
        slabAt(b, section.inset(-.1), y1 - 1.48, .49, reveal);
        corners(b, section.inset(.45), y0, y1, 1.42, granite);
    };
    shaft(b, podium.inset(1.6), -6., 8., smoke);
    fins(b, podium, 0., 8.2, int(podium.w / 6), int(podium.d / 6), 1.17, 1.24, granite);
    course(podium, 8., 40., spandrel);
    course(base.inset(-4.), 40., 100., rose);
    for (double h : {60., 80.})
        slabAt(b, base.inset(-4.14), h, 1.17, granite);
    course(base, 100., shoulder, rose);
    fins(b, base, 101., shoulder - 2., 9, 9, .37, .39, edge);
    course(base.inset(3.4), shoulder, lip, spandrel);
    shaft(b, base.inset(4.), lip, lip + 1.4, vents);
    Plan cap = base.inset(5.6);
    switch (number) {
    case 1:
        b.taper(up * (lip + 1.4), up * 176., cap.w, cap.d, 19., 18., copper);
        slabAt(b, {18, 17}, 176.15, .42, flashingCopper);
        break;
    case 2: {
        // Curved copper shell broken into patinated panels and radial ribs.
        auto dome = [](int i, int k) {
            double v = 1.4 * double(k) / 7.;
            return ring(2. * pi * i / 32., 23.1 * std::cos(v)) + up * (181.7 + 15.6 * std::sin(v));
        };
        for (int i = 0; i < 32; ++i) {
            for (int k = 0; k < 7; ++k) {
                b.quad(dome(i, k), dome(i + 1, k), dome(i + 1, k + 1), dome(i, k + 1),
                       (i + 3 * k) % 9 == 0 ? flashingCopper : copper);
                if (!(i % 2))
                    b.beam(dome(i, k), dome(i, k + 1), .23, .26, flashingCopper);
            }
            b.triangle(dome(i, 7), dome(i + 1, 7), up * 197.5, copper);
        }
        break;
    }
    case 3:
        b.taper(up * (lip + 1.2), up * 225.9, cap.w, cap.d, .64, .64, copper);
        for (auto edge : cap.corners(lip + 1.24))
            b.beam(edge, up * 226., .38, .51, flashingCopper);
        for (int i = 1; i < 5; ++i) {
            double f = i * .2;
            Plan p{cap.w * (1. - f) + .63 * f, cap.d * (1. - f) + .63 * f};
            auto a = p.corners(std::lerp(lip + 1.3, 226., f));
            for (int j = 0; j < 4; ++j)
                b.beam(a[j], a[(j + 1) % 4], .26, .24, flashingCopper);
        }
        b.box(up * 226.1, .86, .51, .86, redLight);
        break;
    default:
        for (int i = 0; i < 3; ++i)
            shaft(b, cap.inset(2.6 * (i + 1)), lip + 1.3 + i * 3.6, lip + 4.9 + i * 3.6, copper,
                  flashingCopper);
        break;
    }
}
void liberty200(Builder& b) {
    financial(b, 1, {62, 102, 1, -22}, {45, 46}, 154., 161.);
}
void liberty225(Builder& b) {
    financial(b, 2, {90, 130, 9, 23}, {58, 60}, 169., 180.5);
}
void vesey200(Builder& b) {
    financial(b, 3, {79, 82, 4, 0}, {56.4, 58.7}, 190., 198.);
}
void vesey250(Builder& b) {
    financial(b, 4, {80, 80, 1, -1}, {56.5, 56.5}, 132., 140.);
}

// Glazed barrel vault open to the esplanade between the four towers.
void winterGarden(Builder& b) {
    constexpr double start = -23., end = 46.;
    constexpr Paint vault{0x4f6567, glass};
    shaft(b, {end - start, 37, (start + end) * .5, 0}, -6., 26., curtain, glassEdge);
    fins(b, {end - start, 37, (start + end) * .5, 0}, 1., 26., 11, 9, .32, .46, nickel);
    auto arch = [](double x, int i) {
        double angle = i * pi / 24.;
        return Vec3{x, 26. + 18.7 * std::sin(angle), -18.5 * std::cos(angle)};
    };
    for (int i = 0; i < 24; ++i) {
        auto a = arch(start, i), c = arch(start, i + 1), d = arch(end, i + 1), e = arch(end, i);
        b.quad(a, c, d, e, vault);
        b.triangle({start, 26, 0}, c, a, vault);
        b.triangle({end, 26, 0}, e, d, vault);
        b.beam(a, e, .18, .16, frame);
        for (int j = 0; j <= 11; ++j) {
            double x = std::lerp(start, end, double(j) / 11);
            b.beam(arch(x, i), arch(x, i + 1), .46, .53, nickel);
        }
    }
    for (int i = 1; i < 12; ++i) {
        Vec3 p = arch(start - .19, i * 2);
        b.beam({p.x, 26., p.z}, p, .18, .22, pale);
    }
    slabAt(b, {8, 39, start - 3., 0}, 8.3, .78, nickel);
}

// 200 West Street has a bow facing the Hudson and two flat side wings.
void west200(Builder& b) {
    constexpr Paint skinA = skin(0x8a8b87, Ribbon), skinB = skin(0x476168, Ribbon);
    constexpr std::array<Vec3, 4> base{{{-36, 0, -37}, {-11, 0, 37.5}, {23, 0, 38}, {23, 0, -38}}};
    constexpr std::array<Vec3, 4> wing{{{22.9, 0, -26}, {22.9, 0, 33.5}, {44., 0, 26.5}, {27, 0, -26.7}}};
    constexpr std::array<Vec3, 4> north{
        {{-17., 0, -43.4}, {-15., 0, -37.1}, {22.95, 0, -37.95}, {17., 0, -54.8}}};
    constexpr std::array<Vec3, 4> south{{{-11., 0, 37.3}, {-11., 0, 63}, {56.3, 0, 63}, {44., 0, 26.6}}};
    prism(b, south, -5., 30., skinB);
    prism(b, base, -5., 55., skinB);
    for (const auto& p : {wing, north}) {
        prism(b, p, -6., 205., skinB);
        prism(b, p, 205., 208., vents, flashing);
    }
    std::array<Vec3, 23> plan;
    for (size_t i = 0; i + 1 < plan.size(); ++i) {
        double t = 1.102 * double(i) / 21.;
        plan[i] = {-23.5 + 84.6 * (1. - std::cos(t)), 0., -37.7 + 84.6 * std::sin(t)};
    }
    plan.back() = {23., 0, -38.};
    prism(b, plan, 55., 222.6, skinA, flashing);
    for (size_t i = 0; i < plan.size(); ++i) {
        auto a = plan[i], c = plan[(i + 1) % plan.size()];
        if (i + 2 < plan.size())
            wall(b, a + up * 222.6, c + up * 222.6, c + up * 228., a + up * 228., skinA);
        double high = i + 2 < plan.size() ? 228. : 222.6;
        b.beam(a + up * high, c + up * high, .67, .93, pale);
        for (double y : {71., 119., 159., 199., 218.})
            b.beam(a + up * y, c + up * y, .42, .82, nickel);
        if (i + 2 < plan.size())
            b.beam(a + up * 55., a + up * 228., .34, .34, frame);
    }
    machineRoom(b, {22., 20., 5., -19.}, 222.6, 4.2);
    machineRoom(b, {11., 13., 12., 3.}, 222.6, 2.5);
}
void hotel(Builder& b) {
    // The rose tag on the whole parcel describes the brick panels.
    // Break the south wing into alternating punched windows, dark returns
    // and the low glass gallery on North End Avenue.
    constexpr Paint russet = skin(0x905848, Brick, true), charcoal = skin(0x464142, Brick, true);
    constexpr std::array<Vec3, 5> footprint{
        {{-41., 0, -27.}, {-41., 0, 48.}, {40., 0, 48.}, {40., 0, 12.}, {19., 0, -48.}}};
    prism(b, footprint, -6., 12.5, smoke, granite);
    Plan facing{62., 25., -9., 34.};
    shaft(b, facing, 12.5, 47., russet);
    fins(b, facing, 12.5, 46., 9, 4, .61, .53, granite);
    shaft(b, {22., 58., -29., -7.}, 12.5, 42., charcoal);
    shaft(b, {25., 65., 8., -7.}, 12.5, 43., russet);
    shaft(b, {7., 51., -8., -5.}, 12.5, 41., smoke);
    machineRoom(b, {34., 8., -16., 35.}, 47., 2.64);
    for (double y : {15., 35., 46.})
        slabAt(b, facing.inset(-.22), y, .75, granite);
    for (int i = -4; i <= 3; ++i) {
        shaft(b, {3.2, .22, -10. + i * 7., 46.55}, 14., 46., smoke);
        b.box({-10. + i * 7., 12., 48.2}, 3.92, .36, 2., nickel);
    }
}

// The same brick colour covers the double-glazed Riverhouse court and the
// 31-storey return in the source. In the western elevation only the spandrels
// and narrow piers are brick. Preserve the bend beside the esplanade.
void riverhouse(Builder& b) {
    constexpr Paint brick = skin(0x79534b, Ribbon, true), bay = skin(0x57666d, Vision, true);
    constexpr std::array<Vec3, 7> west{{{-36.4, 0, -34.5},
                                        {-29.6, 0, -20.3},
                                        {-20.3, 0, 3.7},
                                        {-13.5, 0, 15.9},
                                        {-5., 0, 15.9},
                                        {-12., 0, -9.7},
                                        {-22., 0, -34.3}}};
    Plan east{12., 50.3, 28., -9.4}, high{46.4, 19.5, 9.6, 25.5};
    prism(b, west, -4., 44.8, brick);
    shaft(b, east, -4., 44.8, brick);
    shaft(b, high, -5., 104., brick);
    slabAt(b, high.inset(-.13), 42., .47, frame);
    for (int i = 0; i < 6; ++i) {
        double x = -12.2 + i * 8.5;
        b.box({x, 52.3, 35.34}, .61, 103.4, .37, granite);
    }
    for (const auto& side : {west[0], west[1], west[2]})
        b.box(side + up * 22., .46, 44.2, .46, granite);
    for (int i = 0; i < 3; ++i) {
        auto a = west[i], c = west[i + 1];
        b.beam(a + up * 44.7, c + up * 44.7, .47, .59, nickel);
        for (double y : {6.2, 17.5, 29., 40.5})
            b.beam(a + up * y, c + up * y, .32, .41, nickel);
    }
    Plan polished{8., 20.3, -9.86, 25.5};
    shaft(b, polished, -4., 105., bay);
    shaft(b, high.inset(.4), 104., 107., bay);
    slabAt(b, high.inset(-.41), 107., .63, nickel);
    machineRoom(b, {17, 9, 16, 25}, 107., 1.5);
    machineRoom(b, {6, 18, 28, -22.}, 44.8, 1.7);
}

void mercantile(Builder& b) {
    constexpr Paint facade = skin(0x857c71, Piers), upper = skin(0x746f67, Ribbon);
    constexpr std::array<Vec3, 7> plinth{{{-24.3, 0, -38.},
                                          {-22.9, 0, -17.8},
                                          {-19.7, 0, -4.4},
                                          {-2.6, 0, 38.4},
                                          {1.6, 0, 38.5},
                                          {25.3, 0, 38.7},
                                          {25.6, 0, -37.5}}};
    constexpr std::array<Vec3, 7> off{{{-21., 0, -33.7},
                                       {-20.8, 0, -24.4},
                                       {-18.3, 0, -9.6},
                                       {-15.7, 0, -1.6},
                                       {-.5, 0, 34.},
                                       {21.7, 0, 33.5},
                                       {22.2, 0, -33.4}}};
    prism(b, plinth, -3., 36., facade, flashing);
    prism(b, plinth, 36., 61., upper, granite);
    prism(b, off, 61., 76.3, curtain, flashing);
    for (double y : {6., 32., 36., 60.5})
        for (size_t j = 0; j < plinth.size(); ++j)
            b.beam(plinth[j] + up * y, plinth[(j + 1) % plinth.size()] + up * y, .63, .74, flashing);
    machineRoom(b, {16., 26., 6., -10.}, 76.3, 3.1);
}

void tradeThree(Builder& b) {
    constexpr auto outer = skin(0x5c7488, Vision);
    constexpr Plan podium{83., 60., -9., 0.}, middle{56., 36., 1., 0.};
    shaft(b, podium, -7., 39., smoke);
    shaft(b, podium, 39., 55.5, outer);
    shaft(b, podium, 55.5, 63., vents);
    fins(b, podium, 0., 55., 14, 10, .48, .69, pale);
    for (int j = 1; j <= 6; j++)
        slabAt(b, podium.inset(-.31), j * 9., .56, frame);
    shaft(b, middle, 63., 344., reflective);
    shaft(b, middle, 344., 352., vents, flashing);
    for (int side : {-1, 1}) {
        double top = side < 0 ? 281. : 220.;
        Plan wing{50., 12.1, 0., side * 24.11};
        shaft(b, wing, 63., top - 6., curtain);
        shaft(b, wing, top - 6., top, vents);
        fins(b, wing, 63., top, 8, 3, .31, .35, pale);
        // The expressed steel trusses terminate independently on each side.
        for (int edge : {-1, 1}) {
            double x = 1. + edge * 28.25, z = side * 12.;
            for (double a : {z - 5.3, z + 5.3})
                b.box({x, 201., a}, .98, 276., 1.02, nickel);
            for (int i = 0; i < 14; ++i) {
                double low = 63. + 19.6 * i;
                b.beam({x, low, z - 5.3 * side}, {x, low + 9.8, z + 5.3 * side}, .78, .71, frame);
                b.beam({x, low + 9.8, z + 5.3 * side}, {x, low + 19.6, z - 5.3 * side}, .78, .71, frame);
                b.beam({x, low, z - 5.3}, {x, low, z + 5.3}, 1.02, .46, frame);
            }
        }
    }
    for (auto c : middle.corners(352.1))
        b.box(c, .55, .41, .55, redLight);
}
void tradeFour(Builder& b) {
    constexpr std::array<Vec3, 4> upper{
        {{-13.4, 0, -27.8}, {-30.7, 0, 22.5}, {31., 0, 28.}, {14., 0, -27.5}}};
    constexpr std::array<Vec3, 3> side{{{-43., 0, -27.8}, {-30.7, 0, 22.5}, {-13.4, 0, -27.8}}};
    constexpr std::array<Vec3, 4> base{{{-41., 0, -31.4}, {-29.9, 0, 28.}, {40., 0, 28.}, {38., 0, -33.}}};
    prism(b, base, -6., 25., smoke, flashing);
    prism(b, upper, 25., 310., reflective, flashing);
    prism(b, side, 25., 220., curtain, slab);
    for (auto a : upper)
        b.beam(a + up * 25., a + up * 310., .26, .34, nickel);
    for (double y : {93., 159., 217., 304.})
        for (int i = 0; i < 4; ++i)
            b.beam(upper[i] + up * y, upper[(i + 1) % 4] + up * y, .35, .86, frame);
    machineRoom(b, {22., 7., -22., -17.}, 220., 2.1);
    for (auto c : upper)
        b.box(c + up * 310., .53, .39, .53, redLight);
}

void tradeSeven(Builder& b) {
    constexpr std::array<Vec3, 4> plan{
        {{-25., 0, -40.4}, {-24.6, 0, 23.6}, {24.4, 0, 40.8}, {24.5, 0, -22.8}}};
    prism(b, plan, -6., 23., vents);
    prism(b, plan, 23., 217., skin(0x788797, Vision));
    prism(b, plan, 217., 225., smoke, flashing);
    for (int i = 0; i < 4; ++i) {
        auto a = plan[i], c = plan[(i + 1) % 4];
        for (double y : {23., 74., 145., 215., 224.8})
            b.beam(a + up * y, c + up * y, .36, .77, nickel);
        for (int j = 1; j < 26; ++j) {
            Vec3 pillar = a + (c - a) * (double(j) / 26);
            b.beam(pillar, pillar + up * 23., .34, .43, frame);
        }
    }
    machineRoom(b, {17., 11., -3., -13.}, 225., 2.5);
}

// The source contains the entire proposed 374 m 2 WTC. Keep this lot low
// during construction. Equipment and staging are illustrative.
void tradeSite(Builder& b) {
    constexpr Paint steelwork{0xb35d36, steel}, hoarding{0x52707d};
    Plan plot{84, 38};
    slabAt(b, plot, -1.6, 6.5, slab);
    auto edge = plot.corners(2.21);
    for (int i = 0; i < 4; ++i)
        b.beam(edge[i], edge[(i + 1) % 4], .32, 4.6, hoarding);
    for (int i = -3; i <= 3; ++i)
        for (int j = -1; j <= 1; ++j) {
            double x = i * 11., z = j * 11.5;
            b.box({x, 4., z}, .93, 5.8, .93, steelwork);
            if (i < 3)
                b.box({x + 5.5, 6.8, z}, 11., .84, .61, steelwork);
        }
    machineRoom(b, {26., 11., -12., -5.}, 6.3, 4.2);
    for (int i = 0; i < 5; ++i)
        b.box({31., 4., -14. + i * 3.}, 10., 3.5, 2.6, ceramic);
}
void oculus(Builder& b) {
    constexpr Paint enamel{0xeae9e4, steel}, soffit{0xc3c9c5, steel};
    // Each wing is an independent rib rising through the sloping roof.
    // Leave the far end of the arch open between the ribs.
    struct Rib {
        Vec3 foot, shoulder, ridge, tip;
    };
    auto arch = [](double t, int s) {
        double f = std::sqrt(std::max(0., 1. - t * t)), x = 54.5 * t;
        return Rib{{x, -3., s * (2. + 14.6 * f)},
                   {x, 8. + 2.1 * f, s * (3. + 13.34 * f)},
                   {x, 11.6 + 11.5 * f, s * .63},
                   {x + 6.4 * t, 15.5 + 31.6 * f, s * (9.3 + 24.4 * f)}};
    };
    for (int s : {-1, 1}) {
        for (int i = 0; i <= 46; ++i) {
            double t = (i - 23.) / 23.;
            auto rib = arch(t, s);
            b.beam(rib.foot, rib.shoulder, .76, 1.34, enamel);
            b.beam(rib.shoulder, rib.ridge, .78, 1.47, enamel);
            auto joint = rib.shoulder + (rib.ridge - rib.shoulder) * .58;
            auto mid = joint + (rib.tip - joint) * .67;
            b.beam(joint, mid, .73, 1.16, enamel);
            b.beam(mid, rib.tip, .54, .65, enamel);
            if (!i)
                continue;
            auto last = arch(t - 1. / 23., s);
            b.beam(last.ridge, rib.ridge, .83, .93, soffit);
            if (s < 0) {
                b.quad(rib.shoulder, last.shoulder, last.ridge, rib.ridge, glassEdge);
                b.quad(rib.foot, last.foot, last.shoulder, rib.shoulder, glassEdge);
            } else {
                b.quad(last.shoulder, rib.shoulder, rib.ridge, last.ridge, glassEdge);
                b.quad(last.foot, rib.foot, rib.shoulder, last.shoulder, glassEdge);
            }
        }
    }
}

// The upper apartments in the source start 46 metres above a missing base.
// The brick wings fall back to a glazed head facing River Terrace.
void solaire(Builder& b) {
    constexpr auto brick = skin(0x734e44, Brick, true), blue = skin(0x476b78, Vision, true);
    constexpr std::array<Vec3, 6> lower{
        {{-12.5, 0, -32.}, {-16., 0, -2.6}, {-16.2, 0, 14.}, {4., 0, 26.}, {18., 0, 4.}, {19., 0, -16.}}};
    constexpr std::array<Vec3, 6> higher{{{-11.2, 0, -24.3},
                                          {-14.4, 0, .6},
                                          {-14.8, 0, 12.3},
                                          {2.8, 0, 23.2},
                                          {13.6, 0, 5.1},
                                          {9.6, 0, -12.1}}};
    prism(b, lower, -5., 46., brick, granite);
    prism(b, higher, 46., 79., brick, slab);
    for (double y : {5., 41., 45.9, 77.})
        for (size_t i = 0; i < lower.size(); ++i) {
            auto shape = y > 46. ? higher : lower;
            b.beam(shape[i] + up * y, shape[(i + 1) % shape.size()] + up * y, .49, .53, flashing);
        }
    shaft(b, {3., 13., -14.4, 3.}, 2., 77., blue);
    machineRoom(b, {10., 22., -1., -.5}, 79., 6.4);
}

void performingArts(Builder& b) {
    constexpr Paint marble{0x60ddd5c3}, joint{0x918b81};
    shaft(b, {42, 40}, -6., 8., smoke);
    b.box(up * 25., 47.9, 34., 47.1, joint);
    for (int i = 0; i < 4; i++) {
        auto n = ring(i * .5 * pi), t = ring((i + 1) * .5 * pi);
        double d = i % 2 ? 23.57 : 23.97;
        double dx = i % 2 ? 2. : 1.963;
        for (int j = 0; j < 24; j++)
            for (int k = 0; k < 17; k++) {
                auto c = n * d + t * ((j - 11.5) * dx) + up * (9. + k * 2.);
                bool gold = (std::abs(2 * j - 23) + std::abs(k - 8) * 2) % 7 == 3;
                uint32_t wash = uint32_t((std::abs(2 * j - 23) * 3 + std::abs(k - 8) * 5) % 7) * 0x020202u;
                b.panel(c, t * (.496 * dx), up * .986, Paint{marble.rgb - wash - (gold ? 0x0e1015u : 0u)});
            }
        b.beam(n * (d - 1.) + up * 7.88 - t * 23.6, n * (d - 1.) + up * 7.88 + t * 23.6, 2.51, .33, black);
    }
    // Wide exterior stair against the glazed lobby.
    for (int i = 0; i < 24; ++i)
        b.box({0., i * .165, 30. - i * .38}, 29., .33, .41, flashing);
    for (int sign : {-1, 1})
        b.beam({sign * 14.4, 1., 30.}, {sign * 14.4, 4.76, 21.2}, .17, .18, nickel);
}

// The upper thirteen floors project beyond both sides of the core.
// Place each room group once so interior corner windows remain visible.
void leonard(Builder& b) {
    constexpr auto panes = skin(0x668096, Clear, true);
    constexpr Paint deck{0x777a81}, fascia{0xbabec2, steel};
    shaft(b, {38., 34.}, -4., 14., smoke);
    for (int level = 0; level < 56; ++level) {
        double y = 14. + 4.17 * level;
        int band = level < 43 ? level / 3 : level;
        double factor = level < 43 ? .52 : 1.;
        double xs = ((band * 3) % 7 - 3) * 2.1 * factor, zs = ((band * 5) % 9 - 4) * 1.55 * factor;
        Plan floor{29. - (band % 4) * 1.37 * factor, 27. - (band % 5) * 1.39 * factor, xs, zs};
        shaft(b, floor, y + .1, y + 4.17, panes);
        Plan balcony = floor.inset(-1.17);
        int side = level % 2 ? 1 : -1;
        if (level % 3) {
            balcony.w += 4.2;
            balcony.x += side * 2.1;
        } else {
            balcony.d += 3.7;
            balcony.z += side * 1.85;
        }
        slabAt(b, balcony, y, .49, fascia);
        if (level > 6) {
            auto corners = balcony.corners(y + 1.22);
            for (int i = 0; i < 4; ++i)
                b.beam(corners[i], corners[(i + 1) % 4], .094, .10, frame);
        }
        if (level == 55)
            slabAt(b, floor.inset(-1.), y + 4.16, .6, deck);
    }
    machineRoom(b, {10., 8., 1., 0.}, 247.5, 2.);
}

void tier(Builder&, double, double, double, double, Paint, int);
void wall40(Builder& b) {
    constexpr Paint stone = skin(0xd3c5ac, Piers), rim{0x95ae9a, steel};
    Plan podium{54, 37, -4., 1.};
    shaft(b, podium, -7., 89., stone);
    fins(b, podium, 3., 88., 18, 12, .62, .71, ledge);
    tier(b, 89., 129., 39.3, 30.8, stone, 12);
    tier(b, 129., 210., 28.8, 28.5, stone, 10);
    tier(b, 210., 225., 26.6, 26., stone, 8);
    tier(b, 225., 230., 24.8, 24.8, stone, 8);
    b.taper(up * 230., up * 262., 23., 23., 2.5, 2.5, copper);
    for (auto edge : Plan{23., 23.}.corners(230.)) {
        b.beam(edge, up * 262. + (edge - up * 230.) * .11, .44, .47, rim);
        b.taper(edge, edge + up * 7., 2.3, 2.3, .39, .39, copper);
    }
    for (int i = 0; i < 4; ++i) {
        auto n = ring(i * pi * .5), t = ring((i + 1) * pi * .5);
        for (int k = -1; k <= 1; ++k) {
            auto pos = n * 10. + t * (k * 5.) + up * 234.;
            b.panel(pos, t * .93, up * 2.6, black);
            b.beam(pos - t * 1.13 + up * 2.6, pos + up * 3.3, .25, .3, rim);
            b.beam(pos + t * 1.13 + up * 2.6, pos + up * 3.3, .25, .3, rim);
        }
    }
    b.tube(up * 261., up * 268., 1.7, flashingCopper, 10, true);
    b.tube(up * 268., up * 282.7, .32, frame, 8, true);
    b.box(up * 282.7, .55, .55, .55, redLight);
}

void pine70(Builder& b) {
    constexpr auto stone = skin(0xbdb092, Piers);
    for (int sign : {-1, 1}) {
        Plan wing{25., 31., sign * 22., 0.};
        shaft(b, wing, -7., 59., stone);
        shaft(b, wing.inset(2.), 59., 92., stone);
        shaft(b, wing.inset(5.), 92., 113., stone);
        fins(b, wing, 1., 59., 9, 9, .52, .57, ledge);
    }
    tier(b, -7., 162., 31., 23., stone, 9);
    tier(b, 162., 237., 22.2, 20., stone, 8);
    for (int sign : {-1, 1}) {
        shaft(b, {6., 10., sign * 13.5, .0}, 108., 237., stone);
        shaft(b, {2.8, 6.3, sign * 11.6, .0}, 223., 243., stone);
    }
    tier(b, 237., 242., 20.7, 18.7, stone, 7);
    tier(b, 242., 249., 14.8, 12., stone, 6);
    for (int i = 0; i < 6; ++i)
        slabAt(b, {12.5 - i * 1.65, 10. - i * 1.2}, 250. + i * 2.5, 2.55, i > 3 ? nickel : ledge);
    b.tube(up * 262., up * 272., 1.1, nickel, 10, true);
    b.tube(up * 271., up * 290., .59, pale, 8, true);
    for (int i = 0; i < 4; ++i)
        b.beam(ring(i * pi * .5, 4.) + up * 255., up * 266., .78, .78, pale);
    b.box(up * 290., .54, .46, .54, redLight);
}

void exchange20(Builder& b) {
    constexpr auto stone = skin(0xc7bba5, Piers);
    constexpr std::array<Vec3, 6> block{{{-20., 0, -18.7},
                                         {-33.4, 0, 14.4},
                                         {-31.8, 0, 21.4},
                                         {32.3, 0, 21.5},
                                         {33.3, 0, 9.7},
                                         {-15.5, 0, -21.6}}};
    prism(b, block, -7., 70., stone, ledge);
    for (int k = 0; k < 2; ++k) {
        std::array<Vec3, 6> upper{};
        for (int i = 0; i < 6; ++i)
            upper[i] = block[i] * (.91 - .09 * k);
        prism(b, upper, 70. + 20. * k, 90. + 15. * k, stone, flashing);
    }
    std::array<Vec3, 12> plan{};
    for (int i = 0; i < 12; ++i)
        plan[i] = ring((i + .43) * pi / 6., 13.3) + Vec3{-8.7, 0., 2.6};
    prism(b, plan, 83., 214., stone, flashing);
    for (auto a : plan)
        b.beam(a + up * 91., a + up * 217., .84, .82, ledge);
    for (auto& a : plan)
        a = a * .86 + Vec3{-1.22, 0., .36};
    prism(b, plan, 214., 226., stone, ledge);
    for (auto a : plan)
        b.beam(a + up * 213., a + up * 227., .54, .51, ledge);
    machineRoom(b, {8, 7, -8.6, 2.8}, 226., 1.42);
}

void woolworth(Builder& b) {
    constexpr auto stone = skin(0xd4ccbb, Piers);
    Plan entry{35., 45.};
    shaft(b, entry, -4., 111., stone);
    fins(b, entry, 3., 112., 10, 14, .89, .91, ceramic);
    for (int k : {-1, 1}) {
        shaft(b, {26., 13., -30., k * 15.9}, -4., 93., stone);
        fins(b, {26., 13., -30., k * 15.9}, 0., 99., 10, 6, .53, .88, ceramic);
    }
    tier(b, 111., 120., 33.6, 33.6, stone, 10);
    tier(b, 120., 170., 29.2, 29.2, stone, 9);
    tier(b, 170., 194., 24.1, 24.1, stone, 7);
    std::array<Vec3, 8> crown{};
    for (int i = 0; i < 8; ++i)
        crown[i] = ring((i + .5) * pi / 4., 10.8);
    prism(b, crown, 194., 211., stone, ceramic);
    for (int i = 0; i < 8; ++i) {
        auto a = crown[i], c = crown[(i + 1) % 8];
        b.triangle(a + up * 211., c + up * 211., up * 238., copper);
        b.beam(a + up * 210., up * 238., .48, .68, flashingCopper);
        auto base = a * 1.085 + up * 194.;
        b.box(base + up * 8., 1.8, 18., 1.8, ceramic);
        b.taper(base + up * 17., base + up * 25., 2., 2., .29, .29, copper);
    }
    for (auto p : Plan{27., 27.}.corners(163.)) {
        b.box(p + up * 5., 2.7, 17., 2.7, ceramic);
        b.taper(p + up * 13., p + up * 22., 3.1, 3.1, .37, .37, copper);
    }
    b.tube(up * 236., up * 241.4, .61, pale, 8, true);
}
void park30(Builder& b) {
    constexpr auto stone = skin(0xc8bca7, Piers, true);
    tier(b, -6., 31., 37., 43., stone, 12);
    tier(b, 31., 218., 25.9, 32.3, stone, 10);
    tier(b, 218., 259., 22.4, 29.2, stone, 8);
    tier(b, 259., 274., 19.3, 25.4, stone, 7);
    shaft(b, {9., 22.}, 274., 282., stone);
    for (auto p : Plan{13., 18.}.corners(275.))
        b.box(p + up * 3., 2.2, 7., 2.2, ceramic);
    machineRoom(b, {7, 13}, 282., 2.7);
}

void tier(Builder& b, double low, double high, double width, double depth, Paint p, int ribs) {
    shaft(b, {width, depth}, low, high, p);
    b.box(up * (high - .65), width + .67, 1.3, depth + .67, ledge);
    for (int side : {-1, 1}) {
        for (int i = 0; i <= ribs; ++i)
            b.box({(double(i) / ribs - .5) * (width - .5), (low + high) * .5, side * depth * .5}, .54,
                  high - low, .54, ledge);
        int ends = std::max(3, int(ribs * depth / width));
        for (int i = 1; i < ends; ++i)
            b.box({side * width * .5, (low + high) * .5, (double(i) / ends - .5) * depth}, .54, high - low,
                  .54, ledge);
    }
}
void empire(Builder& b) {
    tier(b, -7, 18, 128, 58, limestone, 26);
    tier(b, 18, 75, 94, 50.6, limestone, 20);
    tier(b, 75, 90, 71.3, 50.7, limestone, 16);
    tier(b, 90, 115, 67.9, 41.5, limestone, 15);
    tier(b, 115, 255, 55.8, 41.6, limestone, 18);
    tier(b, 255, 290, 51.8, 37.6, limestone, 16);
    tier(b, 290, 310, 45.3, 29.1, limestone, 14);
    tier(b, 310, 320, 43.4, 26.9, limestone, 13);
    tier(b, 320, 329, 37.4, 20.9, limestone, 10);
    for (int side : {-1, 1}) {
        // The central setbacks carry narrow metallic window surrounds
        // interrupted by the pale piers of the two projecting wings.
        for (int i = -2; i <= 2; i++) {
            Plan p{3.44, 1.33, i * 6.16, side * 20.74};
            shaft(b, p, 90., 258., darkStone, ledge);
            for (int s : {-1, 1})
                b.box({p.x + s * 1.79, 172.5, p.z}, .33, 172., 1.78, pale);
        }
        for (double x : {-16., -10., 10., 16.})
            b.box({x, 304., side * 14.72}, .41, 29, .29, softWhite);
        b.box({0., 319.6, side * 13.74}, 43., .47, .39, softWhite);
        machineRoom(b, {4.31, 14., side * 24.1, 0.}, 290., 4.7);
        for (int s : {-1, 1})
            b.box({s * 18., 301., side * 14.54}, 1.38, 23., 1.34, ledge);
    }
    b.tube(up * 327., up * 333., 10.7, pale, 32, true);
    b.tube(up * 332., up * 374., 5., iron, 24, true);
    for (int i = 0; i < 12; ++i) {
        Vec3 u = ring(i * pi / 6);
        b.beam(up * 328. + u * 11., up * 348. + u * 6., 1.36, 1.45, nickel);
        b.beam(up * 348. + u * 6., up * 373. + u * 5., 1.27, 1.32, pale);
        b.beam(up * 327. + u * 11.4, up * 345. + u * 7.22, .48, .48, light);
    }
    for (double y : {333., 344., 349., 361., 366., 373., 379.})
        band(b, y, y < 347 ? 9.3 : 6.1, .95, pale);
    b.tube(up * 373., up * 379., 5.95, {0x557789, glass}, 24, true);
    b.tube(up * 379., up * 396., 2.73, nickel, 12, true);
    b.tube(up * 396., up * 425., 1.52, iron, 12, true);
    b.tube(up * 425., up * 443.2, .57, pale, 10, true);
    for (int i = 0; i < 11; ++i)
        b.tube(up * (396. + i * 2.6), up * (397. + i * 2.6), 2., pale, 10, true);
    b.box(up * 443.2, .9, .8, .9, redLight);
}

void chrysler(Builder& b) {
    constexpr auto porcelain = skin(0xded8cd, Piers);
    tier(b, -7, 56, 61, 56, porcelain, 12);
    tier(b, 56, 107, 50, 44, porcelain, 10);
    tier(b, 107, 182, 38, 36, porcelain, 10);
    tier(b, 182, 219, 33, 32, porcelain, 8);
    b.box(up * 211., 34., 1.56, 33., black);
    for (int s : {-1, 1})
        for (int r : {-1, 1}) {
            Vec3 shoulder{s * 16.16, 206., r * 15.67};
            b.beam(shoulder - up * 6., shoulder + up * 12., 2.17, 2.07, pale);
            b.taper(shoulder - up * 2., shoulder + Vec3{s * 4.1, 2., r * 4.1}, 3.2, 3.2, .72, .72, nickel);
        }
    // Seven stainless sunbursts. Each arch returns to the smaller
    // drum above, with a fan of dark triangular windows near its rim.
    for (int j = 0; j < 7; ++j) {
        double y = 214. + j * 8.47, w = 16.4 - j * 1.79, h = 14.5 - j * .72;
        double inner = w - 1.79;
        b.box(up * (y + 3.95), 2. * inner, 10., 2. * inner, nickel);
        for (int i = 0; i < 4; ++i) {
            auto n = ring(i * pi / 2), t = ring((i + 1) * pi / 2);
            Vec3 base = n * w + up * y;
            auto arc = [&](double a, double s = 1.) {
                return base + (t * (w * std::cos(a)) + up * (1.9 + h * std::sin(a))) * s;
            };
            int count = 11 - j;
            for (int k = 0; k < count; ++k) {
                double a = k * pi / count, c = (k + 1) * pi / count;
                auto l = arc(a), r = arc(c);
                b.triangle(base, l, r, k % 2 ? pale : nickel);
                b.quad(r, l, l - n * 1.9, r - n * 1.9, frame);
                auto left = arc(.71 * a + .29 * c, .73) + n * .12;
                auto right = arc(.29 * a + .71 * c, .73) + n * .12;
                auto peak = arc((a + c) * .5, .95) + n * .12;
                b.triangle(left, peak, right, black);
                b.beam(l, r, .24, .27, light);
                b.beam(l, arc(a, .22), .11, .17, frame);
            }
        }
    }
    b.tube(up * 268., up * 278., 2.81, nickel, 16, true);
    b.tube(up * 277., up * 292., 1.66, pale, 14, true);
    b.tube(up * 291., up * 305., .94, nickel, 12, true);
    b.tube(up * 305., up * 319., .41, pale, 8, true);
    for (int i = 0; i < 9; ++i) {
        double y = 281. + i * 2.47;
        b.tube(up * y, up * (y + .23), i < 5 ? 1.85 : 1.1, frame, 12, true);
    }
    b.box(up * 319., .68, .7, .68, redLight);
}

void vanderbilt(Builder& b) {
    // Four interlocking shafts rise to separate oblique cuts. Ribs and
    // horizontal ceramic spandrels contrast with the clear observation decks.
    constexpr auto blue = skin(0x526677, Vision);
    constexpr Plan base{65., 62., -6., 5.6};
    shaft(b, base, -6., 18., smoke);
    for (int i = 0; i < 4; ++i) {
        auto a = base.corners(7.)[i];
        auto c = base.corners(7.)[(i + 1) % 4];
        for (int j = 0; j < 6; ++j) {
            auto u = a + (c - a) * (j / 6.);
            auto v = a + (c - a) * ((j + 1.) / 6.);
            b.beam(u - up * 6., v + up * 13., 1.41, 1.53, pale);
        }
    }
    auto shell = [&](Plan foot, Plan crest, double low, double high, double dx, double dz) {
        auto l = foot.corners(low), h = crest.corners(high, dx, dz);
        for (int i = 0; i < 4; i++) {
            int j = (i + 1) % 4;
            wall(b, l[i], l[j], h[j], h[i], blue);
            b.beam(l[i], h[i], .71, .74, frame);
        }
        b.quad(h[0], h[1], h[2], h[3], frame);
    };
    constexpr Plan west{12.4, 51., -31.1, 12.4}, north{40.1, 35., -4.78, -2.2}, summit{59., 50., -7.7, 12.81},
        east{32., 42., 9.4, 7.32};
    shell(base.inset(-1.4), summit, 17.9, 307., 0., 0.);
    shell({16.4, 58., -31., 8.8}, west, 19., 311., 0., -.11);
    shell({48., 48., -2.7, -1.3}, north, 18., 313., 0., 0.);
    shell({36., 51., 9.5, 9.}, east, 17., 312., 0., 0.);
    for (double y = 36.; y < 305.; y += 26.91) {
        double t = (y - 18.) / 289.;
        auto p = Plan{67.8 - 8.8 * t, 64.8 - 14.8 * t, -6. - 1.7 * t, 5.6 + 7.21 * t};
        slabAt(b, p.inset(-.15), y, .32, frame);
    }
    shaft(b, summit.inset(.52), 307., 324., reflective, flashing);
    for (double y : {307., 311., 315., 320., 324.}) {
        slabAt(b, summit.inset(-.58), y, .65, nickel);
        slabAt(b, summit.inset(-.64), y + .5, .19, light);
    }
    // Cantilevered glass bays on the south elevation.
    for (double x : {-21., 4.}) {
        shaft(b, {4.1, 2.91, x, 38.81}, 314., 318.8, reflective, glassEdge);
        slabAt(b, {4.41, 3.12, x, 38.81}, 314., .22, frame);
    }
    auto crown = [&](Plan p, double low, double high, double dx, double dz) {
        shaft(b, p, low, high, reflective, pale, dx, dz);
        auto a = p.corners(low), c = p.corners(high, dx, dz);
        for (int i = 0; i < 4; i++) {
            auto j = (i + 1) % 4;
            b.beam(c[i], c[j], .62, .56, pale);
            b.beam(a[i], c[i], .63, .67, nickel);
            b.beam(c[i] + up * .24, c[j] + up * .24, .27, .19, light);
            int n = std::max(2, int(length(c[i] - c[j]) / 5.));
            for (int k = 1; k < n; ++k) {
                double t = double(k) / n;
                b.beam(a[i] + (a[j] - a[i]) * t, c[i] + (c[j] - c[i]) * t, .27, .26, frame);
            }
        }
    };
    crown(east, 324., 343., .21, -.14);
    crown(north, 313., 366., -.24, .11);
    crown({17.6, 29.1, -10.2, .83}, 324., 376., .41, .27);
    crown({14.61, 14.61, -2.1, 1.72}, 359., 395.6, .22, .22);
    auto baseMast = Vec3{-1., 394.8, .61};
    b.tube(baseMast, baseMast + up * 26., 1.25, pale, 12, true);
    b.tube(baseMast + up * 25., baseMast + up * 32.2, .68, nickel, 10, true);
    b.box(baseMast + up * 32.2, .56, .93, .56, redLight);
    for (int s : {-1, 1}) {
        auto rail = Vec3{-24.94, 324., s * 2.3};
        b.beam(rail, rail + up * 35., .42, .57, nickel);
        b.beam(rail + up * 16., rail + up * 21., 3., 2.3, glassEdge);
    }
}

void park270(Builder& b) {
    // The Manhattan grid runs north-south in z. Nine stepped slices
    // share their setbacks across the two street elevations.
    constexpr Paint brass{0x877762, steel}, rim{0xae9d88, steel};
    constexpr auto face = skin(0x565248, Bronze);
    constexpr double height[]{423., 382., 330., 250., 130.};
    constexpr Plan core{36., 34.};
    shaft(b, core, -6., 34., smoke);
    for (int i = -4; i <= 4; i++) {
        int j = std::abs(i);
        double d = 57.49 - 3.31 * j;
        double h = height[j];
        Plan pier{12.27, d, 12.27 * i};
        shaft(b, pier, 26., h, face, frame);
        slabAt(b, pier, 26., .91, black);
        slabAt(b, pier.inset(-.25), h - .35, .73, brass);
        slabAt(b, pier.inset(-.32), h, .18, softWhite);
        corners(b, pier, 25.7, h, .62, brass);
        for (int s : {-1, 1}) {
            double z = d * .5 * s;
            for (int k = -1; k <= 1; ++k)
                b.box({pier.x + k * 3.05, (26. + h) * .5, z}, .26, h - 26., .37, brass);
            auto root = Vec3{i * 9.8, 1.2, s * 15.};
            b.beam(root, {pier.x + 6., 25.9, z}, 1.16, 1.43, rim);
            b.beam(root, {pier.x - 6., 25.9, z}, 1.13, 1.39, brass);
            b.beam(root, root - up * 7.2, 2.4, 1.91, brass);
        }
    }
    for (int s : {-1, 1}) {
        // Full-height diagonals on the narrow ends of each setback.
        double y = 25.;
        for (int i = 4; i >= 0; --i) {
            double x = (i + .5) * 12.27 * s, width = 57.49 - 3.31 * i;
            int n = i > 1 ? 2 : 1;
            for (int j = 0; j < n; ++j) {
                double low = y + (height[i] - y) * j / n;
                double high = y + (height[i] - y) * (j + 1.) / n;
                for (int side : {-1, 1}) {
                    auto corner = Vec3{x, (low + high) * .5, side * (width * .5 - .23)};
                    b.beam({x, low, 0.}, corner, 1.2, 1.47, brass);
                    b.beam(corner, {x, high, 0.}, 1.2, 1.47, rim);
                }
                b.beam({x, low, -width * .5}, {x, low, width * .5}, .85, 1.04, rim);
            }
            y = height[i];
        }
    }
}

void park432(Builder& b) {
    constexpr auto grid = skin(0xc7c8c3, Grid, true);
    constexpr Plan tower{28.32, 28.32};
    constexpr double pitch = 4.72;
    shaft(b, tower, -7., 7. * pitch, grid);
    for (int i = 0; i < 5; ++i) {
        // Two unglazed levels in each repeating section. The open
        // returns, columns and recessed service core are visible across town.
        double y = (12 + i * 15) * pitch;
        double prev = i == 0 ? 7. * pitch : y - 13. * pitch;
        shaft(b, tower, prev, y, grid);
        shaft(b, tower.inset(6.51), y, y + 2. * pitch, vents);
        corners(b, tower.inset(.67), y, y + 2. * pitch, 1.21, ceramic);
        fins(b, tower.inset(.67), y, y + 2. * pitch, 6, 6, 1.31, 1.21, ceramic);
        for (int j = 0; j < 3; ++j)
            slabAt(b, tower, y + pitch * j, .78, ceramic);
    }
    shaft(b, tower, 74 * pitch, 425.2, grid);
    slabAt(b, tower, 425.28, 1.13, ceramic);
    machineRoom(b, {16., 16.}, 425.82, 1.37);
}

void parkTower(Builder& b) {
    constexpr auto sky = skin(0x688399, Clear, true);
    constexpr Plan core{22.42, 29.83}, east{8.62, 23.9, 15.51, 2.22}, south{22.4, 8.7, .2, 19.19},
        low{19.2, 12.31, -20.68, -8.79};
    shaft(b, core, -6., 472., sky, frame);
    shaft(b, south, -6., 127., sky, flashing);
    shaft(b, low, -6., 163., sky, flashing);
    shaft(b, east, 89., 433., sky, frame);
    slabAt(b, east, 89., 1.21, frame);
    corners(b, core, 42., 472., .51, nickel);
    corners(b, east, 89., 433., .34, frame);
    for (double y : {94., 157., 213., 302., 378., 431., 450.}) {
        shaft(b, core.inset(-.21), y, y + 3.65, vents);
        if (y < 431.)
            shaft(b, east.inset(-.21), y, y + 3.65, vents);
    }
    shaft(b, core.inset(-.25), 456., 471., smoke, frame);
    fins(b, core.inset(-.43), 456., 471.9, 16, 19, .24, .22, pale);
    slabAt(b, core.inset(-.5), 471.8, .69, nickel);
    slabAt(b, core.inset(-.58), 471.95, .21, light);
}

void steinway(Builder& b) {
    constexpr Paint bronzeFin{0x877864, steel};
    constexpr auto north = skin(0x657f98, Clear, true);
    constexpr double end[]{200., 248., 283., 308., 328., 343., 358., 373., 383., 393., 405., 417., 435.};
    double low = -6.;
    for (int i = 0; i < 13; i++) {
        // Straight north elevation. The southern edge retreats roughly
        // one bay at each setback, ending in a very narrow blade.
        double d = i == 12 ? 4.72 : 25.3 - 1.71 * i;
        Plan p{18.4, d, 0., d * .5 - 14.47};
        double high = end[i];
        auto a = p.corners(low), c = p.corners(high);
        for (int j = 0; j < 4; ++j) {
            int k = (j + 1) % 4;
            wall(b, a[j], a[k], c[k], c[j], j % 2 ? north : limestone);
        }
        b.quad(c[0], c[1], c[2], c[3], flashing);
        slabAt(b, p.inset(-.14), high - .27, .59, nickel);
        for (int s : {-1, 1}) {
            auto edge = Vec3{s * 9.14, (low + high) * .5, p.z};
            for (double z = -14.1; z < d - 14.46; z += 1.71) {
                double wave = std::sin(z * .51 + i * .49);
                b.box({edge.x, edge.y, z}, .66, high - low, .72 + .24 * wave, bronzeFin);
            }
            b.box(edge + Vec3{0., 0., d * .5}, .61, high - low, .58, nickel);
        }
        low = high;
    }
}

void bryant(Builder& b) {
    // A folded curtain wall around the atrium, two opposing creases and
    // the off-centre mast on Sixth Avenue. Keep the source theatre podium.
    constexpr auto face = skin(0x718894, Clear);
    constexpr std::array<Vec3, 8> foot{{{-38., 0, -34.},
                                        {-38., 0, 11.},
                                        {-27., 0, 14.},
                                        {13., 0, 26.},
                                        {26., 0, 25.},
                                        {37., 0, 9.},
                                        {37., 0, -32.},
                                        {3., 0, -33.}}};
    constexpr std::array<Vec3, 8> crown{{{-36., 235., -31.},
                                         {-36., 256., 5.},
                                         {-25., 248., 5.},
                                         {14., 257., 15.},
                                         {23., 285., 10.},
                                         {37., 291., -10.},
                                         {34., 241., -29.},
                                         {3., 238., -31.}}};
    auto centre = Vec3{1., 244., -6.};
    for (size_t i = 0; i < foot.size(); ++i) {
        size_t j = (i + 1) % foot.size();
        auto a = foot[i] - up * 6., c = foot[j] - up * 6.;
        auto A = crown[i], C = crown[j];
        wall(b, a, c, C, A, face);
        b.triangle(centre, A, C, slab);
        b.beam(a, A, .83, .78, nickel);
        b.beam(A, C, .92, .91, pale);
        for (int k = 1; k < 16; ++k) {
            double t = double(k) / 16.;
            auto p = a + (A - a) * t, q = c + (C - c) * t;
            b.beam(p, q, .29, .52, frame);
        }
    }
    auto mast = Vec3{26., 258., -.6};
    b.tube(mast, mast + up * 54., 1.56, nickel, 14, true);
    b.tube(mast + up * 54., mast + up * 81., 1.06, pale, 12, true);
    b.tube(mast + up * 81., mast + up * 108., .63, nickel, 10, true);
    for (int i = 0; i < 18; i++) {
        auto r = mast + up * (29. + i * 3.61);
        b.tube(r, r + up * .98, i < 7 ? 1.97 : 1.26, pale, 12, true);
    }
    b.box(mast + up * 108., .96, .71, .96, redLight);
    machineRoom(b, {13., 11., -17., -19.}, 242., 8.);
    b.tube({-23., 240., -23.}, {-23., 263., -23.}, 1.3, frame, 8, true);
}

void yards30(Builder& b) {
    constexpr auto blue = skin(0x5a7a91, Clear);
    constexpr Plan main{67.4, 49.5, 13.2, -5.}, west{38., 42., -7.7, -16.5}, top{28.1, 42.8, 25.3, -15.5};
    shaft(b, main, -7., 310., blue);
    shaft(b, west, -7., 344., blue);
    shaft(b, top, -7., 340., blue);
    shaft(b, {12.6, 15.7, 46., -28.5}, -7., 140., blue);
    slabAt(b, main.inset(-.36), 309., 1.91, frame);
    shaft(b, main.inset(1.7), 310., 320., smoke, flashing);
    corners(b, main, 64., 309., .56, frame);
    // Inclined sail above the observation deck, resting on two volumes.
    constexpr Plan crown{66.41, 42.7, 6.2, -16.4};
    constexpr double dx = .24, dz = .375;
    shaft(b, crown, 337., 379., blue, frame, dx, dz);
    auto rim = crown.corners(379., dx, dz);
    auto unitX = unit({1., dx, 0.});
    // Triangular skylight within the sloping roof, recessed glass above
    // the top mechanical floor, and the observation deck's horizontal bands.
    auto r0 = rim[0], r1 = rim[1], r2 = rim[2], r3 = rim[3];
    auto middle = (r2 + r3) * .5;
    auto fold = middle - up * 26. + Vec3{.28, 0., 0.};
    auto faceA = r2 + Vec3{.28, 0., 0.}, faceB = r3 + Vec3{.28, 0., 0.};
    b.triangle(faceA, fold, faceB, {0x43556a, glass});
    for (int i = 1; i < 17; ++i) {
        double t = i / 17.;
        b.beam(fold + (faceA - fold) * t, fold + (faceB - fold) * t, .31, .49, black);
    }
    b.beam(faceA, fold, .96, 1.06, nickel);
    b.beam(fold, faceB, .96, 1.06, nickel);
    b.triangle(r2 + up * .5, r3 + up * .5, (r0 + r1) * .5 + up * .5, glassEdge);
    for (int i = 0; i < 11; ++i) {
        auto p = r0 + (r1 - r0) * ((i + .5) / 11.) + up * .77;
        b.beam(p, p + unitX * 66.91, .54, .5, frame);
    }
    for (double y : {341., 347., 353., 359.})
        slabAt(b, crown.inset(-.13), y, .88, frame);
    for (int i = 0; i < 4; ++i) {
        auto a = rim[i], c = rim[(i + 1) % 4];
        b.beam(a, c, .81, .71, pale);
        b.beam(a + up * .32, c + up * .32, .4, .32, light);
        double low = 342.;
        b.beam({a.x, low, a.z}, a, .57, .61, nickel);
    }
    shaft(b, {55., 36., 11., -8.}, 318., 339., reflective, frame);
    for (double y : {321., 325., 329., 333., 337.})
        slabAt(b, {56., 37., 11., -8.}, y, .38, frame);
    // Edge projects 24 m beyond the wall. Model an enclosed wedge with
    // an inclined soffit, framed perimeter and triangular glass floor.
    constexpr Vec3 a{38., 335., -19.}, c{14., 335., 7.2}, tip{60.4, 335., 17.7}, keel{33., 321., 1.};
    for (auto e : {std::pair{a, c}, std::pair{c, tip}, std::pair{tip, a}}) {
        auto l = e.first, r = e.second;
        b.triangle(r, l, keel, nickel);
        b.beam(l, r, 1.18, .84, pale);
        b.beam(l - up * .51, r - up * .51, .48, .28, light);
        b.beam(l + up * 2.81, r + up * 2.81, .14, .14, nickel);
        auto n = unit(cross(r - l, up));
        auto v = up * 2.77 + n * .78;
        for (int j = 0; j < 16; ++j) {
            auto p = l + (r - l) * (j / 16.);
            b.beam(p, p + v, .083, .081, frame);
        }
    }
    b.triangle(a, c, tip, flashing);
    b.triangle({39., 335.12, 3.}, {35., 335.12, 9.}, {46., 335.12, 11.}, glassEdge);
    b.beam(tip, keel, 1., 1., pale);
    for (int k = 0; k < 6; ++k) {
        b.beam(keel, c + (tip - c) * (k / 6.), .36, .38, frame);
        b.beam(keel, tip + (a - tip) * (k / 6.), .36, .38, frame);
    }
    for (int i = 0; i < 9; ++i)
        b.box({24., 335.15 + .34 * i, 5.56 - i * .64}, 13., .37, .72, pale);
}

void yards10(Builder& b) {
    constexpr auto blue = skin(0x56738b, Clear);
    constexpr Plan east{49.7, 45., 6.2, .0}, body{27.1, 47.9, -17.24, -.6};
    shaft(b, {78., 68., -3.2, -3.1}, -7., 78., curtain);
    shaft(b, body, 76., 165., blue);
    shaft(b, east, 76., 240., blue);
    shaft(b, {31.7, 15.2, 11., -19.41}, 72., 241., smoke);
    shaft(b, east.inset(.52), 239., 257., blue, slab, -.65, .04);
    auto rim = east.inset(.52).corners(257., -.65, .04);
    for (int i = 0; i < 4; ++i) {
        b.beam(rim[i], rim[(i + 1) % 4], 1.22, .87, pale);
        b.beam(rim[i], Vec3{rim[i].x, 77., rim[i].z}, .93, .68, nickel);
    }
    for (int j = 0; j < 12; ++j) {
        double t = (j + .5) / 12.;
        auto a = rim[0] + (rim[1] - rim[0]) * t + up * .49;
        auto c = rim[3] + (rim[2] - rim[3]) * t + up * .49;
        b.beam(a, c, .35, .53, nickel);
    }
    b.beam(rim[0], rim[2], 1.16, .96, frame);
    slabAt(b, body.inset(-.21), 165., .46, frame);
    machineRoom(b, {7., 34., -24.2, .0}, 165., 3.42);
    for (double y : {90., 134., 157., 198., 237.})
        slabAt(b, east.inset(-.4), y, .82, frame);
}

void pier34(Builder& b) {
    // Holland Tunnel ventilation shaft. Two open walks tie the island
    // structure to Hudson River Park without introducing a land polygon.
    b.box(up * 1.08, 29., 7.8, 49., {0x746e68});
    b.box(up * 5.16, 29.6, .57, 49.6, ledge);
    b.box(up * 19.7, 15.48, 28.54, 32.89, {0xb6a58c});
    b.box(up * 11.12, 16.32, .67, 33.46, ledge);
    for (int s : {-1, 1}) {
        b.box({0., 18.54, s * 12.28}, 15.9, 26.1, 8.45, {0xada08b});
        b.box({0., 34.74, s * 12.28}, 15.89, 6.68, 8.41, {0xb8aa94});
        shaft(b, {15.68, 8.35, 0., s * 12.28}, 38., 40., vents);
        for (int i = 0; i < 3; ++i) {
            double z = 5.4 * (i - 1);
            shaft(b, {.69, 4.27, s * 7.69, z}, 14., 30., vents, frame);
            for (double y : {14.22, 19.27, 24.46, 29.94})
                b.box({s * 7.95, y, z}, .67, .32, 4.71, flashing);
            b.box({s * 7.84, 9.1, z}, .32, 2.8, 1.9, black);
        }
        shaft(b, {6.24, .61, 0., s * 16.49}, 13.1, 31.1, vents, frame);
        b.box({0., 34., s * 16.6}, 4.89, 1.26, .29, flashing);
        b.tube({s * 4.8, 39., s * 12.71}, {s * 4.8, 43., s * 12.71}, .11, nickel, 7, true);
        auto at = [&](double x, double z, double y) { return Vec3{x, y, s * 14.12 + z + x * .032}; };
        b.beam(at(14., 0., 4.48), at(350., 0., 4.48), 7.8, 1.31, granite);
        for (int sign : {-1, 1}) {
            double side = sign * 3.77;
            b.beam(at(14., side, 6.24), at(350., side, 6.24), .11, .14, frame);
            for (int j = 0; j < 56; ++j) {
                double x = 14. + j * 6.;
                b.box(at(x, side, 5.7), .14, 1.19, .14, frame);
                b.box(at(x, sign * 2.92, 1.34), .77, 7., .92, {0x4b4740});
                if (sign == s && j % 4 == 0) {
                    auto p = at(x, side, 5.07);
                    b.tube(p, p + up * 4.1, .11, black, 6);
                    b.box(p + up * 4.23, .41, .37, .41, lampLight);
                }
            }
        }
    }
}

constexpr Sight newYork[]{
    {"One World Trade Center", "New York", {40.713002, -74.013190, 541.3}, 34, 34, 27.6, 0., trade},
    {"Empire State Building", "New York", {40.74843, -73.98566, 443.2}, 63, 29, 29., 0., empire},
    {"Chrysler Building", "New York", {40.75165, -73.97539, 319.}, 32, 30, 29., 0., chrysler},
    {"200 Liberty Street", "New York", {40.710546, -74.015597, 176.}, 33, 39, 16.7, 0., liberty200},
    {"225 Liberty Street", "New York", {40.712502, -74.015437, 197.}, 36, 42, 16.7, 0., liberty225},
    {"200 Vesey Street", "New York", {40.713573, -74.014887, 226.}, 36, 36, 28.7, 0., vesey200},
    {"250 Vesey Street", "New York", {40.714081, -74.016033, 152.}, 39, 38, 29., 0., vesey250},
    {"Winter Garden Atrium", "New York", {40.713160, -74.015470, 45.}, 39, 21, 31., 0., winterGarden},
    {"200 West Street", "New York", {40.714853, -74.014464, 228.}, 38, 49, 30., 0., west200},
    {"Conrad New York Downtown", "New York", {40.715037, -74.015220, 50.}, 34, 36, 31., 0., hotel},
    {"Riverhouse", "New York", {40.715720, -74.016160, 109.}, 35, 37, 31., 0., riverhouse},
    {"300 Vesey Street", "New York", {40.714527, -74.016997, 80.}, 30, 43, 30.5, 0., mercantile},
    {"3 World Trade Center", "New York", {40.710909, -74.011480, 352.}, 47, 33, 25.8, 0., tradeThree},
    {"4 World Trade Center", "New York", {40.710298, -74.012029, 310.}, 42, 33, 29.5, 0., tradeFour},
    {"7 World Trade Center", "New York", {40.713398, -74.012075, 228.}, 29, 39, 11., 0., tradeSeven},
    {"2 World Trade Center site", "New York", {40.712182, -74.011134, 11.}, 49, 27, 16., 0., tradeSite},
    {"The Oculus", "New York", {40.711549, -74.011410, 47.}, 57, 23, 40.7, 0., oculus},
    {"The Solaire", "New York", {40.716478, -74.016122, 86.}, 20, 28, 0., 10., solaire},
    {"Perelman Performing Arts Center",
     "New York",
     {40.712620, -74.012292, 42.},
     24,
     24,
     14.,
     0.,
     performingArts},
    {"56 Leonard Street", "New York", {40.717640, -74.006261, 250.}, 21, 21, 31., 0., leonard},
    {"40 Wall Street", "New York", {40.706965, -74.009692, 283.}, 21, 20, 37., 0., wall40},
    {"70 Pine Street", "New York", {40.706437, -74.007675, 290.2}, 33, 17, 39., 0., pine70},
    {"20 Exchange Place", "New York", {40.705532, -74.009546, 226.}, 33, 22, -9.4, 45., exchange20},
    {"Woolworth Building", "New York", {40.712389, -74.008190, 241.4}, 28, 25, 31., 0., woolworth},
    {"30 Park Place", "New York", {40.712822, -74.009137, 285.}, 19, 21, 30.7, 0., park30},
    {"Statue of Liberty", "New York", {40.689252, -74.044531, 92.99}, 52, 52, -33., 0., libertyIsland},
    {"One Vanderbilt", "New York", {40.753000, -73.978425, 427.}, 40, 36, 29., 0., vanderbilt},
    {"270 Park Avenue", "New York", {40.755975, -73.975968, 423.}, 55, 30, 28.9, 0., park270},
    {"432 Park Avenue", "New York", {40.761616, -73.971843, 426.}, 15, 15, 28.6, 0., park432},
    {"Central Park Tower", "New York", {40.766397, -73.980787, 472.}, 26, 23, 28.8, 80., parkTower},
    {"111 West 57th Street", "New York", {40.764903, -73.977505, 435.}, 11, 16, 28.5, 90., steinway},
    {"One Bryant Park", "New York", {40.755391, -73.984471, 366.}, 39, 35, 29.9, 50., bryant},
    {"30 Hudson Yards", "New York", {40.754000, -74.000950, 395.}, 47, 40, 29., 89., yards30},
    {"10 Hudson Yards", "New York", {40.752654, -74.001437, 273.}, 45, 36, 32., 67., yards10},
    {"Holland Tunnel Ventilation Tower",
     "New York",
     {40.726546, -74.014954, 43.},
     10,
     18,
     8.7,
     0.,
     pier34,
     true},
};
} // namespace
std::span<const Sight> manhattanLandmarks() {
    return newYork;
}
} // namespace frog
