#include "park_details.hpp"
#include "banner.hpp"

namespace frog::park {
namespace {
constexpr double terraceFloor = 1.292, front = -17.72, first = -11.414, span = 4.536;
constexpr Paint fascia{0x01e1dacd, tilework}, bead{0x01bbb39e, tilework}, shade{0x8d8774},
    brass{0x82633d, steel}, clapboard{0xd6d0b6}, copper{0x8caea6, steel}, seam{0x709588, steel},
    verdigris{0x688477, steel}, brick{0x944f3d, ashlar}, slate{0x665744}, oak{0x593924}, inside{0x312519},
    glassPane{0x456164, glass}, parquet{0x017b6555, tilework}, cloth{0xe4daca}, mahogany{0x4c3025},
    deckPlank{0x968373}, shingle{0x8a7265}, canopy{0x8f473d}, brassGlow{0xffbf70, lamp};
constexpr Vec3 quayStart{-18.95, 0., 29.09};
const Vec3 quay = unit({-1., 0., .395}), lakeward = cross(quay, up);

// Standing seams run to the hip line, including the two short roofs.
void hip(Builder& b, Vec3 center, double width, double depth, double rise, double inset, bool alongX,
         Grain& random) {
    Vec3 right = alongX ? east : south, back = alongX ? south : east * (-1.);
    double w = width * .5, d = depth * .5;
    auto ridge = center + up * rise;
    b.beam(ridge - right * (w - inset), ridge + right * (w - inset), .125, .092, verdigris);
    for (double side : {-1., 1.}) {
        auto u = right * side, v = back * side;
        auto eave = center + v * d;
        auto a = eave + u * w, c = ridge + u * (w - inset);
        b.quad(a, c, ridge - u * (w - inset), eave - u * w, tint(copper, .97 + .054 * random()));
        b.triangle(center + u * w - v * d, c, a, tint(copper, .9 + .067 * random()));
        b.beam(a, c, .068, .066, seam);
        b.beam(center + u * w - v * d, c, .068, .066, seam);
        b.beam(a, eave - u * w, .146, .155, seam);
        b.beam(center + u * w - v * d, a, .146, .155, seam);
        int count = int(width / .527);
        for (int j = 1; j < count; j++) {
            double x = width * j / count - w;
            double t = std::min(1., (w - std::abs(x)) / inset);
            auto p = eave + u * x;
            b.beam(p, p + (up * rise - v * d) * t, .024, .041, tint(seam, .89 + .126 * random()));
        }
        count = int(depth / .527);
        for (int j = 1; j < count; j++) {
            double z = depth * j / count - d;
            auto p = center + u * w + v * z;
            b.beam(p, p + (up * rise - u * inset) * (1. - std::abs(z) / d), .024, .041, seam);
        }
    }
}
void pane(Builder& b, Vec3 foot, Vec3 normal, double width, double height, bool night) {
    auto side = cross(up, normal);
    auto p = foot + up * (height * .5);
    b.panel(p, side * (width * .5), up * (height * .5), night ? Paint{0xffdaa2, litOffice} : glassPane);
    int count = int(std::ceil(width / .546));
    for (int i = 0; i <= count; i++) {
        auto q = p + normal * .044 + side * (width * (double(i) / count - .5));
        auto t = (i == 0 || i == count) ? .087 : .029;
        b.beam(q - up * (height * .5), q + up * (height * .5), t, t, fascia);
    }
    for (int j = 0; j <= 4; j++) {
        auto q = foot + normal * .054 + up * (height * j / 4.);
        double h = (j == 0 || j == 4) ? .092 : .044;
        b.beam(q - side * (width * .5), q + side * (width * .5), .064, h, clapboard);
    }
}
void northWing(Builder& b, Grain& random) {
    b.box({-.63, 3.046, -23.598}, 31.802, 4.874, 13.442, clapboard);
    hip(b, {-.616, 5.526, -23.645}, 32.74, 13.996, 2.721, 5.234, true, random);
    b.box({-.61, 5.368, -23.601}, 32.307, .226, 13.785, fascia);
    b.box({-.4, 3.082, -13.971}, 31.546, 3.573, 6.26, clapboard);
    for (int i = 0; i < 3; i++) {
        double x = (i - 1) * 8.492;
        double z = -28.621;
        b.box({x, 6.143, z}, 3.839, .262, 2.836, verdigris);
        b.panel({x, 6.636, z}, Vec3{0, .481, 1.258}, east * 1.765, glassPane);
        b.beam({x - 1.762, 6.618, z}, {x + 1.762, 6.618, z}, .065, .105, fascia);
    }
    for (int i = 0; i < 5; i++)
        pane(b, {-16.543, 1.639, -28.884 + 2.635 * i}, east * (-1.), 2.349, 3.342, i % 3 == 1);
    for (int i = 0; i < 10; i++)
        pane(b, {-14.608 + i * 3.104, 1.626, -30.337}, south * (-1.), 2.61, 2.885, i % 3 == 2);
    for (int i = 0; i < 4; i++)
        pane(b, {15.306, 1.648, -28.548 + i * 3.461}, east, 2.86, 3.11, i % 3 == 1);
    // The brick pediment above the west windows has a round ventilator,
    // a pale keystone and stepped shoulders.
    auto p = Vec3{-16.367, 4.867, -14.515};
    b.triangle(p - south * 3.358, p + south * 3.358, p + up * 2.649, brick);
    b.box(p - up * .071, .332, .224, 6.881, fascia);
    b.box(p + Vec3{4.408, .057, 0}, 9.238, .27, 6.874, copper);
    for (double sign : {-1., 1.}) {
        auto u = p + south * (sign * 3.49), v = p + up * 2.723;
        auto dx = east * 8.84;
        if (sign < 0.)
            b.quad(u, v, v + dx, u + dx, copper);
        else
            b.quad(v, u, u + dx, v + dx, copper);
        b.beam(u - east * .059, v - east * .059, .202, .135, fascia);
        for (int i = 0; i < 7; i++) {
            auto q = u + (v - u) * ((i + .64) / 7.) - up * .168;
            b.box(q, .197, .228, .239, i % 2 ? brick : bead);
        }
    }
    auto vent = p + up * .85;
    b.tube(vent, vent - east * .082, .452, bead, 16, true);
    b.tube(vent, vent - east * .173, .35, inside, 16, true);
    for (int i = -2; i <= 2; i++) {
        double r = std::sqrt(.35 * .35 - .118 * .118 * i * i);
        b.box(vent - east * .186 + up * (.118 * i), .046, .032, r * 2., shade);
    }
    pane(b, {-16.178, 1.624, -14.167}, east * (-1.), 5.336, 2.92, true);
    b.box({11.056, 3.251, -9.723}, 12.699, 3.998, 13.438, clapboard);
    b.box({11.312, 5.339, -9.715}, 12.953, .328, 13.789, verdigris);
    for (int i = 0; i < 4; i++)
        pane(b, {17.451, 1.683, -15.21 + 3.296 * i}, east, 2.622, 2.822, i % 3 == 1);
    b.box({7.041, 6.458, -12.95}, 4.032, 2.155, 8.411, verdigris);
    b.box({7.041, 7.603, -12.95}, 4.139, .213, 8.52, seam);
    for (double z : {-18.602, -13.31}) {
        auto q = Vec3{-11.196, 5.321, z};
        b.tube(q, q + up * 2.899, .148, zinc, 12);
        b.tube(q + up * 2.897, q + up * 3.112, .31, zinc, 12, true);
    }
}
void pavilion(Builder& b, Grain& random) {
    b.box({1.031, 3.357, 4.583}, 13.79, 4.681, 45.033, clapboard);
    b.box({-.274, 6.106, -14.955}, 14.743, 2.791, 4.32, verdigris);
    hip(b, {1.232, 5.777, 7.665}, 18.97, 10.429, 1.966, 3.24, false, random);
    hip(b, {1.213, 5.718, 22.9}, 10.227, 7.006, 2.192, 4.523, false, random);
    b.box({-.164, 6.424, -4.935}, 3.206, 1.421, 15.951, verdigris);
    b.box({-.164, 7.196, -4.935}, 3.345, .137, 16.15, copper);
    b.box({-.136, 5.659, 20.672}, 8.366, .18, 7.961, seam);
    b.box({-.159, 5.754, 20.612}, 7.793, .053, 7.36, slate);
    // Dormer and grouped flues on the lake-facing slope.
    auto q = Vec3{-4.454, 5.625, 7.738};
    b.box(q + up * .829, 2.186, 1.88, 2.115, shingle);
    b.box(q + Vec3{-1.163, .906, 0}, .172, 1.471, 1.647, inside);
    for (int i = 0; i < 7; i++)
        b.box(q + Vec3{-1.278, .266 + .188 * i, 0}, .105, .036, 1.444, oak);
    hip(b, q + up * 1.783, 2.521, 2.497, .673, 1.024, false, random);
    auto chimney = Vec3{-4.107, 6.657, -7.546};
    b.box(chimney, 1.058, 4.136, .963, brick);
    b.box(chimney + up * 2.096, 1.268, .221, 1.174, slate);
    b.box(chimney + up * 2.262, .981, .149, .875, brick);
    for (double z : {4.164, 4.596}) {
        auto p = Vec3{-2.119, 6.152, z};
        b.tube(p, p + up * 1.571, .092, iron, 9);
        b.tube(p + up * 1.516, p + up * 1.617, .142, zinc, 9, true);
    }
    for (int i = 0; i < 9; i++)
        pane(b, {7.956, 1.652, 1.344 + 2.942 * i}, east, 2.263, 2.953, i % 3 == 1);
    for (int i = 0; i < 4; i++)
        pane(b, {-4.167 + 3.297 * i, 1.616, 27.148}, south, 2.659, 2.66, i % 2 == 1);
}
void colors(Builder& b) {
    auto p = Vec3{-14.77, 4.813, -5.434};
    b.taper(p, p + up * 9.442, .137, .137, .077, .077, fascia);
    b.beam(p + up * 4.79 - south * 1.916, p + up * 4.79 + south * 1.916, .087, .087, fascia);
    for (double sign : {-1., 1.})
        b.tube(p + up * .654, p + up * 4.812 + south * (sign * 1.814), .016, shade, 4);
    b.tube(p + up * 9.389, p + up * 9.531, .098, brass, 8, true);
    auto& cloth = b.meshes.back().vertices;
    auto start = cloth.size();
    banner(b, p + up * 8.125, 2.09, 1.1);
    for (auto i = start; i < cloth.size(); i++)
        cloth[i].color |= 0x01000000u;
}

void awning(Builder& b, double z0, double z1) {
    // Stripes and the scalloped valance are the actual shade geometry.
    // The exposed iron braces cast narrow shadows below the sailcloth.
    constexpr int count = 29;
    for (int i = 0; i < count; i++) {
        double a = std::lerp(z0, z1, double(i) / count), c = std::lerp(z0, z1, double(i + 1) / count);
        Vec3 start{front - .188, 4.745, a}, end{front - 1.255, 4.213, a};
        auto side = south * (c - a);
        Paint color = i % 2 ? canopy : cloth;
        b.quad(start, end, end + side, start + side, color);
        auto down = up * .167;
        b.quad(end + side, end, end - down, end + side - down, tint(color, .84));
        b.triangle(end + side - down, end - down, end + side * .5 - down - up * .041, tint(color, .82));
    }
    for (double z : {z0 + .026, z1 - .026}) {
        b.tube({front - .125, 3.689, z}, {front - 1.241, 4.175, z}, .021, bead, 5);
        b.tube({front - .125, 4.74, z}, {front - 1.248, 4.179, z}, .03, bead, 6);
    }
}
void verandaColumn(Builder& b, double z) {
    Vec3 p{front, 0., z};
    b.box(p + up * 1.412, .685, .286, .698, bead);
    b.box(p + up * 1.567, .725, .101, .74, fascia);
    turn(b, p, fascia,
         {{.332, 1.606},
          {.293, 1.727},
          {.239, 1.789},
          {.211, 4.195},
          {.24, 4.251},
          {.29, 4.262},
          {.302, 4.327},
          {.349, 4.388}});
    b.box(p + up * 4.448, .744, .136, .751, clapboard);
    b.box(p + up * 4.562, .817, .098, .813, fascia);
    b.box(p + up * 4.647, .732, .133, .732, bead);
}
void chair(Builder& b, Vec3 foot, Vec3 back) {
    auto axis = cross(up, back);
    auto top = foot + up * .431;
    b.beam(top - back * .196, top + back * .196, .404, .067, oak);
    for (double side : {-1., 1.}) {
        auto p = foot + axis * (side * .171);
        b.beam(p - back * .171, p + up * .43 - back * .164, .035, .035, mahogany);
        b.beam(p + back * .168, p + up * .929 + back * .238, .043, .046, mahogany);
    }
    for (double y : {.778, .881}) {
        auto p = foot + up * y + back * .231;
        b.beam(p - axis * .211, p + axis * .211, .061, .084, oak);
    }
}
void dinner(Builder& b, Vec3 p, Grain& random) {
    auto centre = p + up * .771;
    b.tube(p, centre, .082, oak, 7);
    b.tube(p + up * .026, p + up * .082, .286, mahogany, 9);
    turn(b, p, cloth, {{.653, .39}, {.597, .543}, {.549, .771}, {.49, .789}, {.001, .789}}, 10);
    for (double side : {-1., 1.}) {
        auto away = ring(side * 1.424 + .368 * random());
        chair(b, p + away * .784, away);
        auto plate = centre + away * .356;
        b.tube(plate + up * .024, plate + up * .045, .119, ivory, 9, true);
        auto stem = plate + east * (side * .159) + up * .013;
        b.tube(stem, stem + up * .116, .029, bead, 5);
    }
    auto candle = centre + up * .086;
    b.tube(candle - up * .071, candle, .081, brass, 8);
    b.box(candle + up * .034, .056, .067, .057, brassGlow);
}
void restaurant(Builder& b, Grain& random) {
    b.box({-12.507, 4.792, 9.001}, 11.821, .283, 42.302, verdigris);
    b.box({-12.515, 4.628, 9.025}, 11.699, .058, 42.276, mahogany);
    b.box({-7.273, 4.243, 8.886}, 3.386, .262, 42.474, slate);
    b.box({-7.124, 4.61, 9.063}, 3.11, .622, 42.116, inside);
    b.box({front + .02, 4.721, 9.081}, .746, .353, 42.113, clapboard);
    b.box({front - .021, 4.927, 9.081}, .829, .116, 42.212, fascia);
    b.box({front - .061, 4.636, 9.081}, .79, .083, 42.231, shade);
    b.box({front - .067, 4.59, 9.081}, .854, .047, 42.229, fascia);
    for (int i = 0; i <= 9; i++) {
        double z = first + i * span;
        verandaColumn(b, z);
        b.box({-11.885, 4.512, z}, 11.447, .216, .229, oak);
        if (i == 9)
            continue;
        double mid = z + span * .5;
        awning(b, z + .266, z + span - .266);
        pane(b, {-5.901, 1.537, mid}, east * (-1.), 3.861, 2.896, i % 3 == 0);
        for (double x : {-15.897, -12.334, -8.171}) {
            auto p = Vec3{x, terraceFloor, mid + .614 * (random() - .5)};
            dinner(b, p, random);
            if (x < -15. || x > -9.) {
                auto lamp = Vec3{x, 3.732, mid};
                b.tube(lamp, lamp + up * .864, .021, brass, 5);
                b.box(lamp - up * .082, .164, .287, .163, brassGlow);
                for (int k = 0; k < 4; k++) {
                    auto o = lamp + ring(k * pi * .5 + pi * .25, .131);
                    b.tube(o + up * .06, o - up * .24, .014, brass, 4);
                }
                b.box(lamp + up * .076, .257, .081, .257, brass);
                b.box(lamp - up * .249, .272, .039, .272, brass);
            }
        }
    }
    for (double z : {-11.881, 30.011}) {
        auto normal = south * (z > 0. ? 1. : -1.);
        b.box({-11.604, 4.548, z}, 12.332, .441, .334, clapboard);
        for (int i = 0; i < 4; i++) {
            auto x = -16.184 + 2.826 * i;
            pane(b, Vec3{x, 1.563, z} + normal * .21, normal, 2.748, 2.754, i % 2);
        }
    }
}
void foundation(Builder& b) {
    b.box({-5.8, -.373, 0}, 27.11, 3.143, 60.625, {0x716858, weathered});
    b.box({-5.8, 1.223, 0}, 27.213, .108, 60.735, granite);
    b.box({-12.432, 1.257, 9.292}, 13.816, .074, 42.051, parquet);
    for (int i = 0; i < 32; i++) {
        double x = -19.283 + .423 * i;
        b.box({x, 1.296, 9.201}, .012, .008, 41.865, shade);
    }
    b.box({-18.935, .951, 4.121}, 1.072, .108, 49.15, slate);
    b.box({-19.456, .384, 4.278}, .095, .193, 48.778, mahogany);
    for (int i = 0; i <= 30; i++) {
        auto p = Vec3{-19.486, 0., -19.854 + 1.613 * i};
        b.tube(p - up * .54, p + up * .944, .094, oak, 8, true);
        if (i % 3 == 0) {
            b.tube(p + up * .43, p + up * .844, .156, charcoal, 8);
            b.tube(p + up * .797, p + up * .858, .172, bead, 8);
        }
    }
    for (int i = 0; i < 7; i++) {
        auto p = Vec3{-18.702, terraceFloor, -28.029 + i * 2.306};
        b.tube(p, p + up * .931, .047, iron, 6);
    }
    for (double y : {1.792, 2.219})
        b.tube({-18.703, y, -28.029}, {-18.703, y, -14.193}, .036, bronze, 6);
}
void skiff(Builder& b, Vec3 center, Vec3 axis, double length, double width, Paint hull) {
    auto across = cross(up, axis);
    // A beamy clinker rowboat. The flatter transom lies against the
    // pontoon and the bow rises clear of the water.
    constexpr int sections = 10;
    auto station = [&](int j, double side, double level) {
        double t = double(j) / sections;
        double w = (.643 + .39 * std::sin(3.521 * t) - .465 * std::pow(t, 3.));
        double rise = .388 + .054 * std::cos(6.3 * t) + .092 * t * t;
        return center + axis * ((t - .5) * length) +
               across * (side * w * width * .5 * (.535 + .464 * level)) + up * ((rise + .15) * level - .15);
    };
    for (int i = 0; i < sections; i++) {
        for (double side : {-1., 1.}) {
            auto a = station(i, side, 0.), c = station(i + 1, side, 0.);
            auto d = station(i + 1, side, .844), e = station(i, side, .844);
            auto f = station(i + 1, side, 1.), g = station(i, side, 1.);
            if (side > 0.) {
                b.quad(c, a, e, d, hull);
                b.quad(d, e, g, f, cloth);
            } else {
                b.quad(a, c, d, e, hull);
                b.quad(e, d, f, g, cloth);
            }
            b.beam(g, f, .067, .052, deckPlank);
        }
        b.quad(station(i, -1, .34), station(i + 1, -1, .34), station(i + 1, 1, .34), station(i, 1, .34), oak);
    }
    for (int i : {0, sections}) {
        auto a = station(i, -1., 0.), c = station(i, 1., 0.), d = station(i, 1., 1.), e = station(i, -1., 1.);
        if (i == 0)
            b.quad(a, c, d, e, hull);
        else
            b.quad(c, a, e, d, hull);
        b.beam(d, e, .075, .061, bead);
    }
    for (int i : {2, 5, 8})
        b.beam(station(i, -1., .714), station(i, 1., .714), .273, .046, deckPlank);
    for (double side : {-1., 1.}) {
        auto p = center + across * (side * .189) + up * (.313 + .024 * side);
        b.tube(p - axis * 1.433, p + axis * .934, .03, bead, 6);
        b.beam(p + axis * .906, p + axis * 1.412, .118, .033, deckPlank);
    }
}
void floatingDock(Builder& b, Grain& random) {
    // The rental quay follows the south-east shore, skew to the building.
    auto first = quayStart + up * .57;
    auto last = first + quay * 31.51;
    b.beam(first, last, 2.446, .204, {0x018e7661, tilework});
    for (int i = 0; i < 120; i++) {
        auto p = first + up * .108 + quay * ((i + .5) * 31.51 / 120.);
        b.panel(p, lakeward * 1.196, quay * .127, tint({0x0199826d, tilework}, .79 + .35 * random()));
    }
    for (double side : {-1., 1.}) {
        auto u = lakeward * (side * 1.193);
        b.beam(first + u, last + u, .137, .236, oak);
    }
    for (int i = 0; i < 10; i++) {
        auto p = first + quay * (.212 + i * 3.444);
        auto post = p - lakeward * 1.084;
        b.tube(post - up * 1.26, post + up * .549, .118, oak, 8, true);
        auto c = p + quay * .62 + lakeward * .921;
        b.tube(c, c + up * .19, .052, bronze, 6);
        b.beam(c + up * .191 - quay * .111, c + up * .191 + quay * .111, .086, .064, bronze);
    }
    for (int i = 0; i < 12; i++) {
        auto p = first + quay * (1.496 + i * 2.494);
        auto center = p + lakeward * (3.58 + .13 * random()) - up * .57;
        Paint hull = i % 3 == 1 ? Paint{0x31433c} : Paint{0x3d3732};
        auto axis = unit(lakeward + quay * ((random() - .5) * .147));
        skiff(b, center, axis, 4.16 + .135 * random(), 1.451, hull);
        b.tube(p + lakeward * 1.15 + up * .15, center - axis * 1.969 + up * .454, .021, bead, 4);
    }
    b.beam(first, Vec3{-16.93, 1.209, 29.26}, 1.839, .146, deckPlank);
}
} // namespace

void boathouse(Builder& b) {
    Grain random{1954};
    foundation(b);
    northWing(b, random);
    pavilion(b, random);
    restaurant(b, random);
    colors(b);
    floatingDock(b, random);
}
std::optional<double> boathouseWalk(double x, double z) {
    if (x >= -19.4 && x <= -5.91 && z >= -29.9 && z <= 30.31)
        return terraceFloor;
    Vec3 delta = Vec3{x, 0, z} - quayStart;
    auto along = dot(delta, quay);
    if (along >= 0. && along <= 31.51 && std::abs(dot(delta, lakeward)) <= 1.23)
        return .679;
    return {};
}
} // namespace frog::park
