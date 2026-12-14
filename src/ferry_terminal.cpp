#include "banner.hpp"
#include "ferry_plaza.hpp"
#include "clock_hands.hpp"

namespace frog::architecture {
namespace {
constexpr Paint stone{0xc6c4bf, ashlar}, edge{0xe5e1d9, ashlar}, weathered{0x9e9b97, ashlar},
    castIron{0x30373b, steel}, inset{0x5d6365}, ochre{0xba904f, steel}, sash{0x596366, steel},
    window{0x43525a, glass}, darkGlass{0x283137, glass};
constexpr Vec3 inland{0, 0, 1}, east{1, 0, 0};

// All coordinates are metres relative to the tower. The survey gives
// the dial a diameter of 22 feet. Its unusual floating numerals sit in
// front of the central glazing, with a clear gap to the plaster wall.
void towerClock(Builder& b, Vec3 n) {
    Vec3 right = cross(up, n);
    auto center = n * 5.19 + up * 36.72;
    constexpr Paint ink{0x23221f, steel}, rim{0xa99e86}, opal{0xd7d7c4, lamp};
    auto disc = [&](double r, double back, double face, Paint p) {
        b.tube(center + n * back, center + n * face, r, p, 64, true);
    };
    disc(2.01, -.35, .04, rim);
    disc(1.86, .015, .07, {0x93a8a5, lamp});
    disc(1.29, .055, .09, opal);
    auto ray = [&](double a) { return up * std::cos(a) + right * std::sin(a); };
    auto strip = [&](Vec3 a, Vec3 c, double w, Paint p) {
        b.panel((a + c) * .5, unit(cross(c - a, n)) * (w * .5), (c - a) * .5, p);
    };
    for (int i = 0; i < 60; ++i) {
        auto u = ray(i * pi / 30), v = ray((i + 1) * pi / 30);
        // Annulus, inner and outer rails, radial ties and minute marks.
        auto face = center + n * .105;
        strip(face + u * 2.79, face + v * 2.79, .82, edge);
        for (double r : {2.39, 3.22})
            strip(face + n * .016 + u * r, face + n * .016 + v * r, .055, castIron);
        for (double r : {1.24, 1.88})
            strip(face + n * .021 + u * r, face + n * .021 + v * r, .064, rim);
        strip(face + n * .06 + u * 3.14, face + n * .06 + u * 3.35, .109, ink);
        if (i % 5 == 0) {
            strip(face + n * .028 + u * 1.94, face + n * .028 + u * 2.46, .088, weathered);
            strip(face + n * .044 + u * .08, face + n * .044 + u * 1.86, .037, weathered);
        }
    }
    // The west dial uses the traditional four strokes at four o'clock.
    constexpr std::string_view symbols[]{"XII", "I",   "II",   "III", "IIII", "V",
                                         "VI",  "VII", "VIII", "IX",  "X",    "XI"};
    for (int i = 0; i < 12; ++i) {
        auto u = ray(i * pi / 6.), v = cross(u, n);
        auto run = symbols[i];
        for (size_t j = 0; j < run.size(); ++j) {
            double dx = (double(j) - (double(run.size()) - 1.) * .5) * .267;
            auto p = center + n * .19 + u * 2.38 + v * (dx * .84);
            auto q = center + n * .19 + u * 3.20 + v * (dx * 1.08);
            if (run[j] == 'I')
                strip(p, q, .097, ink);
            else {
                auto d = v * .137, a = run[j] == 'X' ? v * .11 : Vec3{};
                strip(p - a, q + d, .087, ink);
                strip(p + a, q - d, .115, ink);
            }
            strip(p - v * .108, p + v * .108, .052, ink);
            strip(q - v * .126, q + v * .126, .051, ink);
        }
    }
    clockHands(b, center + n * .21, n, 3.244, 0x161a1d);
    disc(.169, .075, .452, ink);
    disc(.079, .444, .476, ochre);
}

void tower(Builder& b) {
    b.box(up * 29.32, 9.81, 22.44, 9.81, stone);
    auto course = [&](double y, double size, double h, Paint p) { b.box(up * y, size, h, size, p); };
    course(40.68, 10.01, .46, edge);
    course(41.9, 9.83, 2.3, weathered);
    course(42.93, 10.33, .43, stone);
    course(43.27, 10.94, .26, edge);
    course(43.58, 10.35, .48, stone);
    course(46.46, 8.03, 5.46, inset);
    course(48.74, 10.58, .59, stone);
    for (int j = 0; j < 5; ++j)
        course(49.24 + j * .61, 10.64 - j * .83, .67, (j & 1) ? stone : edge);
    course(54.52, 5.07, 5.64, inset);
    course(56.86, 6.45, .52, edge);
    for (int side = 0; side < 4; ++side) {
        auto n = ring(side * pi / 2), t = cross(up, n);
        for (int j = -1; j <= 1; ++j) {
            auto p = n * 4.922 + t * (j * 2.72);
            b.panel(p + up * 29, t * 1.21, up * 9.85, weathered);
            b.panel(p + up * 28.92 + n * .022, t * 1.144, up * 9.79, stone);
            for (int i = 0; i < (j ? 1 : 3); ++i) {
                auto q = p + up * (j ? 24.93 : 20.56 + i * 4.37);
                b.panel(q + n * .07, t * .32, up * .97, edge);
                b.panel(q + n * .09, t * .238, up * .89, darkGlass);
                b.panel(q + n * .106, t * .24, up * .041, sash);
            }
            auto col = t * (j * 1.58) + n * 2.916;
            b.panel(col + up * 54.36, t * .46, up * 1.56, darkGlass);
        }
        for (int s : {-1, 1}) {
            auto strip = n * 4.992 + t * (s * 4.61);
            b.beam(strip + up * 18.2, strip + up * 40.51, .68, .57, edge);
            b.box((n + t * s) * 4.37 + up * 46.19, 1.11, 5.01, 1.11, edge);
        }
        towerClock(b, n);
        for (int j = -3; j <= 3; ++j) {
            auto p = n * 4.96 + t * (j * 1.19);
            b.panel(p + up * 41.90, t * .41, up * .512, darkGlass);
            b.beam(p + t * .59 + up * 40.89, p + t * .59 + up * 42.88, .22, .36, stone);
        }
        for (int j = 0; j < 6; ++j) {
            auto c = t * ((j - 2.5) * 1.58) + n * 4.64;
            b.tube(c + up * 43.76, c + up * 48.6, .224, edge, 9);
            for (double y : {44.14, 48.11})
                b.box(c + up * y, .69, .42, .69, edge);
            if (j < 5) {
                auto o = c + t * .79 - n * .572;
                b.panel(o + up * 46.06, t * .58, up * 1.82, darkGlass);
                for (int k = 0; k < 8; ++k)
                    b.panel(o + n * .015 + up * (44.66 + .395 * k), t * .59, up * .071, sash);
            }
        }
        for (int j = 0; j < 4; ++j) {
            auto c = t * ((j - 1.5) * 1.58) + n * 2.97;
            b.tube(c + up * 51.79, c + up * 56.78, .21, stone, 8);
            b.box(c + up * 56.13, .68, .71, .68, edge);
            auto p = (n + t) * (4.51 - j * .51) + up * (49.46 + .61 * j);
            b.tube(p, p + up * .57, .183, ochre, 8, true);
        }
    }
    // Two open drums above the square belfry, then the little cupola.
    for (int j = 0; j < 2; ++j) {
        double r = j ? 1.36 : 1.94, y = j ? 61.47 : 56.88, h = j ? 3.43 : 4.59;
        b.tube(up * y, up * (y + h), r * .74, inset, 16, true);
        for (double k : {0., h - .43})
            b.tube(up * (y + k), up * (y + k + .45), r + .44, edge, 20, true);
        for (int i = 0; i < 12; ++i) {
            auto p = ring(i * pi / 6., r) + up * y;
            b.tube(p + up * .36, p + up * (h - .34), .145, edge, 7);
            b.tube(p + up * (h - .79), p + up * (h - .41), .209, stone, 7);
        }
    }
    for (int i = 0; i < 16; ++i)
        for (int j = 0; j < 5; ++j) {
            auto p = [](int i, int j) {
                double elev = .302 * j;
                return ring(i * pi / 8, 1.59 * std::cos(elev)) + up * (64.88 + 2.14 * std::sin(elev));
            };
            b.quad(p(i, j), p(i + 1, j), p(i + 1, j + 1), p(i, j + 1),
                   (i & 1) ? ochre : Paint{0x89603d, steel});
        }
    b.tube(up * 66.94, up * 67.5, .28, ochre, 12, true);
    b.tube(up * 67.45, up * 71.65, .073, whiteSteel, 7, true);
    banner(b, up * 69.06, 4.18, 2.2);
}

// A round head made from individual voussoirs. Recessed glass, a radial
// fanlight and a separate transom break the continuous dark window band.
void arcade(Builder& b, Vec3 p, Vec3 outward, double r, double h, bool shop) {
    Vec3 x = cross(up, outward), spring = p + up * (h - r);
    double width = shop ? .221 : .169;
    auto q = [&](double a, double radius) { return spring + (x * std::cos(a) + up * std::sin(a)) * radius; };
    constexpr int steps = 12;
    auto front = outward * .11;
    for (int j = 0; j < steps; ++j) {
        double a = pi * j / steps, c = pi * (j + 1) / steps;
        b.quad(q(a, r) + front, q(a, r + width) + front, q(c, r + width) + front, q(c, r) + front,
               j == 5 || j == 6 ? edge : (j % 3 ? stone : weathered));
        b.quad(q(a, r), q(a, r) + front, q(c, r) + front, q(c, r), weathered);
        b.triangle(spring, q(a, r), q(c, r), shop ? darkGlass : window);
        if (j && (r > 2. || j % 2 == 0))
            b.beam(spring + outward * .046, q(a, r) + outward * .046, .063, .057, sash);
    }
    b.panel((spring + p) * .5, x * r, up * ((h - r) * .5), shop ? darkGlass : window);
    for (int sign : {-1, 1}) {
        auto u = x * sign;
        b.beam(p + u * (r + width * .5), spring + u * (r + width * .5), .20, .20, edge);
        b.panel((spring + p) * .5 + u * (r * .347) + outward * .05, x * .063, up * ((h - r) * .5),
                shop ? castIron : stone);
        if (!shop)
            b.panel((spring + p) * .5 + u * (r * .66) + outward * .04, x * .028, up * ((h - r) * .5), sash);
    }
    b.beam(spring - x * r + front, spring + x * r + front, .24, .136, castIron);
    if (shop) {
        auto threshold = p + up * (h * .556);
        b.panel(threshold + front, x * r, up * .226, castIron);
        for (int k = -1; k <= 1; ++k)
            b.panel(threshold + front * 1.23 + x * (k * r * .63), x * (r * .15), up * .027, {0xbe9663, lamp});
        b.panel(p + up * .22 + front, x * r, up * .176, castIron);
    } else {
        b.panel(spring - up * (.647 * (h - r)) + front, x * r, up * .051, sash);
        b.beam(p - x * r, p + x * r, .42, .22, edge);
    }
}

void terminalHall(Builder& b) {
    b.box({0, 6.05, -17.5}, 202.4, 17.95, 46, stone);
    constexpr Paint slate{0x56595a, steel};
    for (double y : {5.65, 6.11, 13.96, 14.81, 15.22})
        b.box({0, y, -17.5}, y == 15.22 ? 203.3 : 202.87, .28, y == 15.22 ? 47.15 : 46.82,
              y == 13.96 ? weathered : edge);
    b.taper({0, 15.28, -17.5}, {0, 18.17, -17.5}, 202.3, 45.9, 197., 6.12, slate);
    b.box({0, 18.64, -17.5}, 196.8, 1.12, 6.15, {0x849899, glass});
    b.box({0, 19.26, -17.5}, 197.23, .28, 6.64, slate);
    for (int j = -38; j <= 38; ++j) {
        b.box({j * 2.55, 18.67, -17.5}, .131, 1.17, 6.39, sash);
        for (int sign : {-1, 1}) {
            b.beam({j * 2.55, 18.25, -17.5 + 3.1 * sign}, {j * 2.55, 15.31, -17.5 + 22.68 * sign}, .068, .082,
                   sash);
        }
    }
    auto wing = [&](Vec3 base, Vec3 front, int count, double interval, int first) {
        auto t = cross(up, front);
        for (int j = 0; j < count; ++j) {
            auto p = base + t * ((j - first) * interval);
            arcade(b, p + up * .19, front, 1.56, 4.46, true);
            arcade(b, p + up * 6.46, front, 1.59, 6.73, false);
            for (int sign : {-1, 1}) {
                auto q = p + t * (sign * (interval * .5 - .13)) + front * .078;
                b.beam(q + up * 6.18, q + up * 13.83, .24, .273, stone);
                b.beam(q + up * 4.58 - t * .21, q + up * 4.58 + t * .21, .37, .21, edge);
            }
        }
    };
    // The wings have two arcades per bay. The upper windows have three
    // lights each. A single giant order spans the entrance pavilion.
    for (int sign : {-1, 1}) {
        wing({sign * 25.26, 0, 5.577}, inland, 18, 4.32, sign > 0 ? 0 : 17);
        wing({sign * 101.29, 0, -17.5}, {double(sign), 0, 0}, 10, 4.49, 4);
    }

    b.box({0, 7.49, 5.61}, 46.4, 16.24, 4.41, stone);
    for (double y : {13.92, 14.52, 15.34, 16.62})
        b.box({0, y, 5.03}, 47.2, .35, 6.86, edge);
    b.box({0, 15.91, 5.23}, 46.75, 1.33, 5.82, stone);
    for (int j = -1; j <= 1; ++j) {
        auto p = east * (9.93 * j) + inland * 7.862;
        arcade(b, p + up * .18, inland, 3.81, 12.82, true);
        b.panel(p + up * 5.56 + inland * .29, east * 3.79, up * 1.03, weathered);
        b.panel(p + up * 5.33 + inland * .31, east * 3.56, up * .606, castIron);
        b.panel(p + up * 4.54 + inland * .35, east * 3.75, up * .125, sash);
        for (int i = -3; i <= 3; ++i) {
            auto stile = p + east * (i * 1.014) + inland * .43;
            b.panel(stile + up * 2.23, east * .066, up * 2.14, castIron);
            b.panel(stile + up * 5.33, east * .055, up * .607, sash);
            b.panel(stile + up * 7.81, east * .042, up * 1.71, sash);
        }
    }
    for (int sign : {-1, 1}) {
        Vec3 side = east * sign;
        for (double dx : {4.30, 5.63, 14.43, 15.62, 22.36}) {
            auto p = side * dx + inland * 8.034;
            b.tube(p, p + up * 13.62, .458, edge, 11);
            for (double h : {.79, 1.08, 11.39, 12.19, 12.67}) {
                b.tube(p + up * h, p + up * (h + .24), .597, stone, 10, true);
            }
            b.box(p + up * .46, 1.37, .83, 1.36, weathered);
            b.box(p + up * 13.16, 1.314, .75, 1.326, edge);
            for (int k = -2; k <= 2; ++k)
                b.tube(p + up * 11.62 + east * (k * .165) + inland * .357,
                       p + up * 12.49 + east * (k * .217) + inland * .522, .113, weathered, 6, true);
        }
        auto p = side * 18.96 + inland * 7.885;
        arcade(b, p + up * .17, inland, 2.18, 6.69, true);
        for (int k = -1; k <= 1; ++k)
            b.panel(p + up * 10.67 + east * (1.41 * k), east * .525, up * 1.493, window);
        b.beam(p + east * 2.32 + up * 8.86, p - east * 2.32 + up * 8.86, .92, .47, edge);
    }
}

// Skeleton lettering welded to the roof truss. The rear of the sign
// reads backwards when looking across the plaza from Market Street.
void portName(Builder& b) {
    auto glyph = [](char c) -> std::string_view {
        switch (c) {
        case 'P':
            return "0009195867544304";
        case 'O':
            return "1050616819090110";
        case 'R':
            return "0009195867544304 3360";
        case 'T':
            return "0969 3930";
        case 'F':
            return "000969 0454";
        case 'S':
            return "685919080615526361501001";
        case 'A':
            return "00294960 1353";
        case 'N':
            return "00096069";
        case 'C':
            return "6859190801105061";
        case 'I':
            return "3930";
        default:
            return {};
        }
    };
    auto line = [&](Vec3 p, Vec3 q) {
        Vec3 m = (p + q) * .5, a = (q - p) * .5, v = unit(cross(q - p, inland * (-1.)));
        Vec3 e = unit(a) * .087;
        b.panel(m, v * .158, a + e, edge);
        b.panel(m + inland * .029, v * (-.169), a + e, castIron);
        b.panel(m - inland * .03, v * .057, a, {0xf7e5ce, lamp});
    };
    auto word = [&](double x, std::string_view name) {
        for (double y : {19.94, 21.35}) {
            auto p = Vec3{x + .13, y, -29.44};
            b.beam(p, p - east * (name.size() * 2.04), .12, .11, castIron);
        }
        for (size_t i = 0; i < name.size(); ++i) {
            auto p = Vec3{x - i * 2.04, 19.53, -29.64};
            if (i % 3 == 0 || i + 1 == name.size()) {
                b.beam(p - up * 3.08 + inland * .21, p + up * 2.52 + inland * .21, .12, .12, castIron);
                b.beam(p - up * 3.08 - inland * 2.51, p + up * 2.48 + inland * .21, .103, .088, castIron);
            }
            Vec3 last{};
            bool move = true;
            auto path = glyph(name[i]);
            for (size_t j = 0; j < path.size();) {
                if (path[j] == ' ') {
                    ++j;
                    move = true;
                    continue;
                }
                auto q = p - east * ((path[j] - '0') * .235) + up * ((path[j + 1] - '0') * .241);
                if (!move)
                    line(last, q);
                last = q;
                move = false;
                j += 2;
            }
        }
    };
    word(35.4, "PORT OF");
    word(-7.5, "SAN FRANCISCO");
}

void bayGallery(Builder& b) {
    constexpr Paint upper{0x65757e, glass};
    b.box({0, 5.05, -42.76}, 201.9, .59, 5.88, weathered);
    b.box({0, 9.53, -42.82}, 202.55, .29, 6.57, sash);
    for (int i = -15; i <= 15; ++i) {
        auto p = east * (6.49 * i) - inland * 40.572;
        arcade(b, p + up * 9.50, inland * (-1.), 2.87, 3.79, false);
        auto bay = p - inland * 4.97;
        b.panel(bay + up * 7.38, east * (-3.24), up * 2.07, upper);
        b.panel(p + up * 2.54, east * (-3.24), up * 2.53, darkGlass);
        for (int j = -2; j <= 2; ++j) {
            auto t = bay + east * (1.298 * j + .645);
            b.panel(t + up * 7.36 - inland * .041, east * (-.045), up * 2.09, zinc);
            b.panel(t + up * 2.42 + inland * 4.93, east * (-.068), up * 2.37, sash);
        }
        b.panel(bay + up * 6.41 - inland * .069, east * (-3.245), up * .067, zinc);
        b.box(bay + up * 2.57 + inland * .23, .31, 4.85, .31, stone);
        b.box(bay + up * 4.68 + inland * 1.64, .169, .17, .174, lampLight);
    }
    portName(b);
}

void landing(Builder& b, Vec3 a, Vec3 c, double w, bool canopy) {
    Vec3 rail = unit(cross(up, c - a)), shift = rail * (w * .48);
    b.beam(a - up * .48, c - up * .48, w, .96, weathered);
    for (int sign : {-1, 1}) {
        auto offset = shift * sign;
        auto x = a + offset, y = c + offset;
        int steps = std::max(1, int(length(c - a) * .38));
        for (int i = 0; i <= steps; ++i) {
            auto p = x + (y - x) * (double(i) / steps);
            b.beam(p, p + up * 1.16, .091, .091, sash);
            if (i % 3 == 0 || i == steps) {
                b.tube(p - up * 5.26, p - up * .77, .264, castIron, 7);
                if (canopy)
                    b.beam(p, p + up * 3.72, .108, .129, whiteSteel);
                else
                    b.box(p + up * .25 + rail * (sign * .45), .38, 1.87, .59, castIron);
            }
        }
        for (double h : {.52, 1.12})
            b.beam(x + up * h, y + up * h, .083, .08, zinc);
    }
    if (canopy) {
        b.beam(a + up * 3.72, c + up * 3.72, w + .67, .25, whiteSteel);
        b.beam(a + up * 3.93, c + up * 3.93, w * .65, .26, {0x637b89, glass});
    }
}

void wharf(Builder& b) {
    // The pier fronts sit above water deliberately missing from bare
    // earth lidar. Keep the piled edges open under the concrete deck.
    landing(b, {-106, .379, -49.26}, {106, .379, -49.26}, 15.72, false);
    for (int i = -17; i <= 17; ++i) {
        auto p = Vec3{i * 6.05, .1, -55.64};
        b.tube(p - up * 5.25, p, .41, inset, 8);
        b.box(p + up * .408, 1.28, .30, .93, castIron);
        b.tube(p + up * .5, p + up * .98, .22, castIron, 8, true);
        b.tube(p + up * .94, p + up * 1.07, .32, sash, 8, true);
    }
    landing(b, {-104., .33, -49}, {-104., .33, -98}, 7.43, false);
    landing(b, {-104., .26, -91}, {-104., -.95, -121}, 4.14, true);
    landing(b, {-104., -.92, -97}, {-104., -.92, -137}, 11.72, false);
    landing(b, {-50., .34, -54}, {-50., .34, -66.6}, 8.42, false);
    landing(b, {135., .35, -38}, {136., .35, -79}, 7.81, false);
    landing(b, {136., .32, -69}, {136., -1.21, -113.4}, 4.72, true);
    landing(b, {136., -1.23, -104.9}, {136., -1.23, -145.8}, 10.38, true);
    landing(b, {22., .328, -55}, {37., .328, -192}, 5.59, false);
    landing(b, {30.7, .331, -191}, {98.48, .331, -191}, 6.01, false);
    landing(b, {98.5, .335, -193}, {114.8, .335, -52}, 5.63, false);
    landing(b, {26.42, .349, -93.3}, {4.76, -1.38, -106.1}, 4.48, true);
    landing(b, {5.9, -1.39, -96.21}, {-4.4, -1.39, -131.6}, 5.03, false);
    landing(b, {32.33, .349, -149.4}, {14., -1.31, -171.1}, 5.21, true);
    landing(b, {12., -1.34, -154.31}, {16.8, -1.34, -192.68}, 4.78, false);
    landing(b, {33., .375, -61.3}, {39.12, .375, -119.4}, 9.37, true);
}
} // namespace

void ferryTerminal(Builder& b) {
    terminalHall(b);
    tower(b);
    bayGallery(b);
    b.start();
    wharf(b);
}
} // namespace frog::architecture
