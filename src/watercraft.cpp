#include "watercraft.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace frog {
namespace {
enum Model : uint32_t { Sloop, Racing, Motor, Excursion, Commuter, Freighter, Count };
struct Finish {
    uint32_t color, material{};
};
constexpr Finish paint{0x1ffffff, 2}, white{0xf0eee5}, snow{0xfffdf1}, canvas{0xe6e3d5}, teak{0xb78a5c},
    nonslip{0x9ea6a3}, black{0x25292c}, navy{0x1e3049}, marine{0x32567e}, brick{0x993d30}, red{0xd54d2d},
    citrus{0xf59235}, cable{0x554f43}, alloy{0xc8ced3, 2}, glass{0x27404d, 1}, lamp{0xffdfaa, 5},
    foam{0xc6dee2, 7};
constexpr Vec3 up{0, 1, 0};
Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - b.y * a.z, a.z * b.x - b.z * a.x, a.x * b.y - b.x * a.y};
}

struct Yard {
    Landmark mesh;

    void vertex(Vec3 p, Vec3 n, Finish finish, float u = 0, float v = 0) {
        mesh.vertices.push_back({float(p.x), float(p.y), float(p.z), float(n.x), float(n.y), float(n.z), u, v,
                                 finish.color, finish.material});
    }
    void tri(Vec3 a, Vec3 b, Vec3 c, Finish finish) {
        auto n = unit(cross(b - a, c - a));
        uint32_t i = uint32_t(mesh.vertices.size());
        vertex(a, n, finish);
        vertex(b, n, finish);
        vertex(c, n, finish);
        mesh.indices.insert(mesh.indices.end(), {i, i + 1, i + 2});
    }
    void quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Finish finish) {
        Vec3 n = unit(cross(b - a, d - a));
        uint32_t i = uint32_t(mesh.vertices.size());
        vertex(a, n, finish);
        vertex(b, n, finish);
        vertex(c, n, finish);
        vertex(d, n, finish);
        mesh.indices.insert(mesh.indices.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
    }
    // The top of the cabin can be set back independently at the bow and
    // stern. Leave the bottom open when it sits flush on the deck.
    void block(Vec3 center, double width, double rise, double depth, Finish finish, double inset = 0,
               double windscreen = 0, double aft = 0) {
        Vec3 left{width * .5, 0, 0}, out{0, 0, depth * .5}, narrow{width * .5 - inset, 0, 0};
        Vec3 bottom = center - out, back = center + out;
        Vec3 frontTop = bottom + Vec3{0, rise, windscreen};
        Vec3 rearTop = back + Vec3{0, rise, -aft};
        quad(frontTop + narrow, frontTop - narrow, rearTop - narrow, rearTop + narrow, finish);
        quad(bottom + left, bottom - left, frontTop - narrow, frontTop + narrow, finish);
        quad(back - left, back + left, rearTop + narrow, rearTop - narrow, finish);
        quad(bottom - left, back - left, rearTop - narrow, frontTop - narrow, finish);
        quad(back + left, bottom + left, frontTop + narrow, rearTop + narrow, finish);
    }
    void rod(Vec3 a, Vec3 b, double radius, Finish finish, int sides = 4) {
        Vec3 f = unit(b - a), u = unit(cross(f, std::abs(f.y) > .9 ? Vec3{1, 0, 0} : up)), v = cross(f, u);
        auto offset = [&](int i) {
            double t = 2 * 180 * rad * i / sides;
            return (u * std::cos(t) + v * std::sin(t)) * radius;
        };
        for (int i = 0; i < sides; i++) {
            auto s = offset(i), t = offset(i + 1);
            quad(a + s, a + t, b + t, b + s, finish);
        }
    }
    // Stations run from the narrow stem to the transom. A boot stripe and
    // rub rail follow the hull, including the upward sweep of the bow.
    void hull(Vec3 p, double lengthM, double beam, double top, Finish deck, Finish stripe,
              bool cargo = false) {
        constexpr std::array<double, 9> station{-.50, -.46, -.38, -.25, -.08, .16, .32, .445, .50};
        constexpr std::array<double, 9> tapered{.035, .26, .53, .79, .96, 1., .95, .82, .72};
        constexpr std::array<double, 9> full{.12, .69, .94, 1., 1., 1., 1., .94, .83};
        auto point = [&](size_t i, double side, double y) {
            double z = station[i], low = std::max(0., 1. - y);
            double width = beam * (cargo ? full : tapered)[i] * (1. - low * (cargo ? .045 : .21));
            double sheer = std::max(0., -z - .2);
            return p + Vec3{side * width * .5, y * top * (1. + sheer * sheer * (cargo ? .3 : 2.4)),
                            z * lengthM * (1. - .056 * low)};
        };
        constexpr double levels[]{-.32, .095, .765, .855, 1.};
        Finish finish[]{cargo ? brick : navy, paint, stripe, paint};
        for (unsigned k = 0; k < 4; k++) {
            auto wall = [&](size_t i, double s, size_t j, double t) {
                auto a = point(i, s, levels[k]), b = point(j, t, levels[k]);
                auto d = point(i, s, levels[k + 1]), c = point(j, t, levels[k + 1]);
                tri(a, b, c, finish[k]);
                tri(a, c, d, finish[k]);
            };
            for (size_t i = 0; i + 1 < station.size(); i++) {
                wall(i, -1, i + 1, -1);
                wall(i + 1, 1, i, 1);
            }
            wall(0, 1, 0, -1);
            wall(station.size() - 1, -1, station.size() - 1, 1);
        }
        for (size_t i = 0; i + 1 < station.size(); i++)
            quad(point(i, 1, 1), point(i, -1, 1), point(i + 1, -1, 1), point(i + 1, 1, 1), deck);
    }
    void rails(Vec3 start, Vec3 end, double h, double r, int posts) {
        rod(start + up * h, end + up * h, r, alloy);
        for (int i = 0; i <= posts; i++) {
            Vec3 p = start + (end - start) * (double(i) / posts);
            rod(p, p + up * h, r * .69, alloy);
        }
    }
    void wake(double transom, double width, double tail, double spread) {
        // A continuous UV domain spans the turbulent centre and both flanks.
        // Move the leading edge slightly inside the waterline at the stern.
        // Split along the centreline and densify near the transom. Mapping
        // one pair of triangles across the whole trapezoid would kink the foam.
        for (int i = 0; i <= 12; i++) {
            double v = i * i / 144., w = width + (spread - width) * v;
            uint32_t k = uint32_t(mesh.vertices.size());
            for (int u = -1; u <= 1; u++)
                vertex({u * w, .20, transom + v * tail}, up, foam, float(u), float(v));
            if (i)
                for (uint32_t j = k; j < k + 2; j++)
                    mesh.indices.insert(mesh.indices.end(), {j - 3, j, j + 1, j - 3, j + 1, j - 2});
        }
    }
    // Sew strips between the luff and the leech. The arc vanishes at
    // either edge and at the head, so the rigging meets both corners.
    void sailcloth(Vec3 tack, Vec3 clew, Vec3 head, double camber, Finish fabric, Finish patch) {
        auto shape = [&](int i, int j) {
            double t = i / 6., v = j / 6.;
            return (tack + (clew - tack) * t + Vec3{camber * 4 * t * (1. - t), 0, 0}) * (1. - v) + head * v;
        };
        // Vehicle triangles are visible from both sides. A second copy of
        // the cloth at identical depth would fight the first under MSAA.
        for (int row = 0; row < 6; row++)
            for (int col = 0; col < 6; col++) {
                auto a = shape(col, row), b = shape(col + 1, row), d = shape(col, row + 1);
                Finish color = row == 4 ? patch : fabric;
                tri(a, b, d, color);
                if (row < 5)
                    tri(d, b, shape(col + 1, row + 1), color);
            }
    }
    void sailing(bool racing) {
        double s = racing ? 1.26 : 1.;
        hull({}, 12.3 * s, 3.7 * s, 1.23 * s, teak, white);
        block({0, 1.19 * s, .32 * s}, 2.41 * s, .46 * s, 4.78 * s, white, .2 * s, .46 * s);
        block({0, 1.65 * s, .32 * s}, 1.91 * s, .17 * s, 3.65 * s, glass, .085 * s, .22 * s);
        block({0, 1.82 * s, .37 * s}, 1.86 * s, .09 * s, 3.73 * s, white);
        block({0, 1.915 * s, 1.66 * s}, .84 * s, .03 * s, .62 * s, navy);
        block({0, 1.24 * s, 3.56 * s}, 1.46 * s, .04 * s, 1.62 * s, navy);
        for (double side : {-1., 1.}) {
            block({side * .95 * s, 1.22 * s, 3.5 * s}, .33 * s, .35 * s, 2. * s, white);
            rod({side * 1.71 * s, 1.23 * s, -.45 * s}, {0, 14 * s, -1.35 * s}, .021 * s, cable);
            rails({side * 1.49 * s, 1.24 * s, -2.9 * s}, {side * 1.49 * s, 1.24 * s, 4.6 * s}, .57 * s,
                  .028 * s, 3);
        }
        Vec3 mast{0, 16.55 * s, -1.35 * s}, pivot{0, 2.38 * s, -1.35 * s};
        Vec3 boom{1.12 * s, 2.45 * s, 4.8 * s}, stem{0, 1.58 * s, -5.83 * s};
        rod({0, 1.71 * s, -1.35 * s}, mast, .099 * s, alloy, 6);
        rod(pivot, boom, .127 * s, alloy);
        rod(stem, mast, .024 * s, alloy);
        rod({0, 1.24 * s, 5.84 * s}, mast, .019 * s, cable);
        rod({-.9 * s, 10.1 * s, -1.35 * s}, {.9 * s, 10.1 * s, -1.35 * s}, .046 * s, black);
        sailcloth(pivot, boom, mast - up * .26 * s, .82 * s, snow, racing ? marine : canvas);
        sailcloth(stem, {.89 * s, 2.54 * s, -.43 * s}, mast - up * .68 * s, racing ? 2.32 * s : 1.14 * s,
                  racing ? citrus : canvas, racing ? red : white);
        block(mast, .108, .092, .108, lamp);
        wake(5.4 * s, 1.0 * s, 19 * s, 6.9 * s);
    }
    void motor() {
        hull({}, 21, 5.75, 2.04, teak, navy);
        block({0, 1.97, .35}, 4.7, .87, 12.9, white, .21, .65, .26);
        block({0, 2.84, .56}, 4.24, 1.06, 11.74, glass, .32, 1.45, .23);
        block({0, 3.90, 1.12}, 4.52, .23, 11.43, white, .05, .18);
        block({0, 4.13, .6}, 3.32, .78, 5.1, white, .19, .35);
        block({0, 4.91, .78}, 2.98, .58, 4.75, glass, .12, .75, .16);
        block({0, 5.49, 1.07}, 3.53, .18, 4.91, white);
        for (double side : {-1., 1.}) {
            rails({side * 2.22, 2.14, -4.5}, {side * 2.28, 2.05, 7.21}, .76, .033, 6);
            rod({side * 2.28, 2.81, 4.68}, {side * 1.68, 5.52, 3.05}, .17, white);
            rod({side * 2.12, 2.83, -3.85}, {side * 1.93, 3.9, -2.88}, .09, alloy);
        }
        rod({0, 5.67, .33}, {0, 7.15, .65}, .103, alloy);
        block({0, 6.69, .58}, 1.43, .17, .45, white);
        block({0, 2.05, 7.2}, 3.39, .48, 1.28, canvas);
        block({0, .61, 10.46}, 3.25, .22, 1.16, teak);
        wake(9.44, 2.3, 51, 16.1);
    }
    void wheelhouse(Vec3 p, double w) {
        block(p, w, .89, 4.95, white);
        block(p + up * .89, w, 1.54, 4.95, glass, -.19, -.48);
        block(p + Vec3{0, 2.43, -.21}, w + 1, .29, 6.03, white);
        for (int i = -2; i <= 2; i++) {
            double x = .2 * w * i;
            rod(p + Vec3{x, .89, -2.48}, p + Vec3{x, 2.43, -2.96}, .08, white);
        }
        Vec3 a = p + Vec3{0, 2.72, 1.14};
        rod(a, a + up * 4.57, .13, alloy, 6);
        block(a + up * 1.92, 2.75, .19, .34, white);
        block(a + up * 4.48, .28, .29, .28, lamp);
        for (double side : {-1., 1.})
            rod(a + Vec3{1.69 * side, 0, 0}, a + up * 2, .09, white);
    }

    void ferry(bool fast) {
        if (fast) {
            for (double side : {-1., 1.})
                hull({side * 3.89, 0, 0}, 39, 3.41, 2.93, nonslip, marine);
            block({0, 1.88, .88}, 10.8, 1.02, 31.78, white, .12, .38, .29);
        } else {
            hull({}, 44.4, 11.55, 2.9, nonslip, white);
        }
        double w = fast ? 10.21 : 9.42;
        Finish stripe = fast ? marine : red;
        // The open observation deck wraps around the upper cabin.
        for (int level = 0; level < 2; level++) {
            double y = 2.86 + level * 2.81, width = w - 1.15 * level;
            double depth = level ? (fast ? 16.5 : 19.94) : 27.69;
            double z = level ? (fast ? -2.27 : -1.88) : 1.32;
            block({0, y, z}, width, .82, depth, white);
            double slope = fast ? 1.34 : .35;
            block({0, y + .82, z}, width, 1.56, depth, glass, 0, slope, .15);
            block({0, y + 2.38, z + (slope - .15) * .5}, width, .19, depth - slope - .15, stripe);
            double bow = z - depth * .5 - .30, aft = level ? (fast ? 10.91 : 14.66) : 16.48;
            double rail = width * .5 + .34;
            block({0, y + 2.57, (bow + aft) * .5}, width + 1.03, .24, aft - bow, white);
            rails({-rail, y + 2.81, aft}, {rail, y + 2.81, aft}, 1.02, .06, 5);
            for (double side : {-1., 1.}) {
                double x = side * .5 * width;
                for (double a = z - depth * .5 + 1.77; a < z + depth * .5 - .53; a += 2.13)
                    block({x, y + .82, a}, .138, 1.56, .19, white);
                for (double a = z + depth * .5 + .71; a < aft - .13; a += 2.56)
                    block({x * 1.01, y, a}, .215, 2.57, .2, white);
                rails({side * rail, y + 2.81, bow}, {side * rail, y + 2.81, aft}, 1.02, .06, 11);
                if (fast) {
                    Vec3 a{x, y + .02, z + depth * .5 - 3.92};
                    rod(a, a + Vec3{0, 2.55, 2.12}, .48, marine);
                    rod(a - Vec3{0, 0, 1.26}, a + Vec3{0, 2.55, .86}, .24, paint);
                }
            }
            for (int i = -2; i <= 2; i++) {
                double x = .205 * width * i;
                Vec3 bottom{x, y + .82, z - depth * .5};
                rod(bottom, bottom + Vec3{0, 1.56, slope}, .107, white);
            }
        }
        for (double side : {-1., 1.}) {
            for (int i = 0; i < 4; i++) {
                Vec3 a{side * 3.98, 8.79, 1.22 + i * 1.51};
                rod(a, a + Vec3{0, 0, 1.31}, .36, canvas, 8);
            }
            // Tapered exhaust housings set aft and clear of the sightlines.
            if (fast) {
                block({side * 2.84, 8.48, 6.35}, 1.56, 1.16, 4.71, white, .17, 1.93);
                block({side * 2.84, 9.64, 7.32}, 1.21, .26, 2.78, black);
            } else {
                Vec3 foot{side * 2.54, 8.48, 5.24};
                block(foot, 1.73, 2.95, 3.44, stripe, .12, .84, -.13);
                block(foot + Vec3{0, 2.95, .48}, 1.49, .67, 2.73, black, .06, .23);
            }
            block({side * 2.4, 5.69, 13.51}, 2.95, .59, 1.25, white);
        }
        wheelhouse({0, 8.48, fast ? -6.84 : -7.95}, 7.13);
        block({0, 8.48, fast ? -1.8 : -2.23}, 4.48, .76, 4.31, nonslip);
        block({0, 8.48, fast ? 9.0 : 10.62}, 4.44, .78, 2.64, white);
        if (fast)
            wake(17.5, 5.14, 104, 32.8);
        else
            wake(19.9, 4.72, 77, 28.51);
    }

    void freighter() {
        hull({}, 210, 32.5, 10.67, nonslip, white, true);
        // Each bay has open ends, but neighbouring stacks share their sides.
        // Only emit the exposed faces. A gap separates successive bays.
        constexpr std::array<Finish, 10> steel{brick,      marine,     {0x485766}, {0xcc6b37}, {0x28706b},
                                               {0x923e39}, {0xb1b1a1}, {0x305271}, {0x87764d}, {0x983732}};
        uint32_t seed = 13;
        auto draw = [&](unsigned n) {
            seed = 1664525u * seed + 1013904223u;
            return (seed >> 9) % n;
        };
        for (int bay = 0; bay < 13; bay++) {
            int rows = bay == 0 ? 8 : bay == 1 ? 10 : 12;
            double z = -79.2 + bay * 12.69;
            block({0, 10.66, z}, rows * 2.46, .53, 12.23, black);
            int levels = bay == 0 ? 2 : bay == 1 ? 3 : bay == 12 ? 4 : 5;
            std::array<int, 12> tiers{};
            for (int i = 0; i < rows; i++)
                tiers[i] = levels - int(draw(7) == 0);
            for (int i = 0; i < rows; i++) {
                double x = (i - rows * .5) * 2.46;
                for (int j = 0; j < tiers[i]; j++) {
                    auto color = steel[draw(steel.size())];
                    Vec3 a{x, 11.18 + j * 2.6, z - 6.06}, b = a + Vec3{2.46, 0, 0};
                    Vec3 c = b + Vec3{0, 0, 12.12}, d = a + Vec3{0, 0, 12.12}, h = up * 2.6;
                    quad(b, a, a + h, b + h, color);
                    quad(d, c, c + h, d + h, color);
                    if (i == 0 || j >= tiers[i - 1])
                        quad(a, d, d + h, a + h, color);
                    if (i == rows - 1 || j >= tiers[i + 1])
                        quad(c, b, b + h, c + h, color);
                    if (j == tiers[i] - 1)
                        quad(b + h, a + h, d + h, c + h, color);
                }
            }
        }
        block({0, 10.66, 82.42}, 18.92, 17.4, 14.12, white, .38);
        block({0, 27.99, 80.95}, 30.9, 1.43, 10.12, white);
        block({0, 29.42, 80.95}, 29.7, 2.03, 9.5, glass, 0, -.6);
        block({0, 31.45, 80.63}, 30.64, .72, 10.83, white);
        for (double side : {-1., 1.}) {
            for (int i = 0; i < 4; i++) {
                block({side * (9.47 - .05 * i), 15. + 3.2 * i, 80.41}, .23, 1.19, 7.03, glass);
                block({side * (9.47 - .05 * i), 16.73 + 3.2 * i, 80.41}, 1.48, .24, 9.44, alloy);
            }
            block({side * 12.7, 14.4, 82.18}, 4.79, 2.8, 9.62, citrus, .44, 1.56, 1.56);
            block({side * 12.7, 10.64, 83.14}, 5.12, 3.76, 10.4, white);
            rod({side * 3.31, 32.12, 80.44}, {0, 39.4, 80.94}, .29, white);
            rails({side * 15.32, 10.67, -68.6}, {side * 15.32, 10.67, 83.64}, 1.36, .13, 30);
        }
        for (int i = -6; i <= 6; i++)
            rod({i * 2.2, 29.42, 76.14}, {i * 2.2, 31.45, 75.59}, .13, white);
        rod({0, 32.1, 80.94}, {0, 42.92, 80.94}, .32, alloy, 6);
        block({0, 37.71, 80.94}, 9.51, .47, .64, white);
        block({0, 41.21, 80.94}, 4.18, .39, .65, white);
        block({0, 10.62, 95.13}, 8.31, 20.2, 9.25, brick, .52, 1.26);
        block({0, 30.82, 95.76}, 7.27, 2.41, 7.99, black);
        rod({0, 10.8, -96.44}, {0, 21.79, -96.44}, .29, white);
        block({0, 21.72, -96.44}, .55, .44, .55, lamp);
    }
};

// Tangent straights and constant-radius turns keep speed and heading
// continuous, even over the wrap or when replaying the camera path backwards.
struct Crossing {
    Model model;
    uint32_t color;
    double ax, az, bx, bz, turn, speed, start;
    Vehicle at(double seconds) const {
        Vec3 a{ax, 0, az}, b{bx, 0, bz};
        Vec3 f = unit(b - a), right{-f.z, 0, f.x};
        double run = length(b - a), half = run + 180 * rad * turn, loop = half * 2;
        double d = std::fmod(std::fmod(seconds, loop / speed) * speed + start, loop);
        if (d < 0)
            d += loop;
        if (d >= half) {
            d -= half;
            std::swap(a, b);
            f = f * (-1.);
            right = right * (-1.);
        }
        Vec3 p = a + right * turn + f * d;
        if (d > run) {
            double angle = (d - run) / turn, c = std::cos(angle), s = std::sin(angle);
            p = b + (right * c + f * s) * turn;
            f = f * c - right * s;
        }
        return {float(p.x), 0, float(p.z), float(std::atan2(f.x, -f.z)), 0, color, model};
    }
};
constexpr Crossing routes[]{
    // The sightseeing boat is east of the bridge for the approach and
    // emerges west of it for the return pass over the headlands.
    {Excursion, 0xbc3923, 380, -2860, -5140, -2860, 205, 10.8, 2967},
    {Commuter, 0x30475a, 2030, -2680, 3080, -5780, 240, 15.1, 3889},
    {Commuter, 0x336186, 3920, -1150, 4440, -3350, 186, 13.7, 5020},
    {Motor, 0xddeadf, -4860, -2150, -5970, -2090, 85, 8.3, 80},
    {Sloop, 0x345559, -3350, -2340, -1580, -2020, 86, 2.86, 690},
    {Sloop, 0xb1c4cf, -1210, -2200, -70, -2400, 96, 2.95, 810},
    {Sloop, 0xf9f6ec, 390, -2270, 1160, -2990, 78, 2.28, 280},
    {Racing, 0x803a2c, -2650, -3580, -560, -3890, 170, 3.89, 80},
    {Sloop, 0xf8f9f6, -1550, -4320, 440, -4270, 127, 2.86, 2830},
    {Sloop, 0xf5f2ea, -1710, -5030, -790, -5400, 118, 2.65, 700},
    {Racing, 0x803a2c, -935, -6320, 1080, -4710, 205, 3.46, 2430},
    {Motor, 0xf9faf6, -1910, -5810, -2300, -4440, 158, 7.55, 123},
    {Sloop, 0xf9f6ec, 1680, -4710, 1630, -3590, 123, 2.48, 120},
    {Motor, 0x2b485d, 1450, -6100, 1610, -5260, 91, 9, 1210},
    {Racing, 0x22738b, 2680, -2570, 3450, -3960, 151, 4, 1420},
    {Sloop, 0xf5f2ea, 2580, -2090, 3330, -1650, 90, 2.8, 40},
    {Sloop, 0x345559, 4100, -4060, 4500, -5510, 102, 2.5, 451},
    {Sloop, 0xb1c4cf, -5880, -2640, -6750, -2940, 68, 2.87, 1420},
    {Racing, 0x2a4463, -7790, -2560, -7270, -3050, 102, 3.12, 1540},
    {Motor, 0x2b485d, -7270, -1760, -4600, -1510, 127, 11.5, 3370},
    {Sloop, 0xf8f9f6, 6090, -5100, 8060, -6790, 188, 2.64, 1680},
    {Sloop, 0xf5f2ea, 3570, -8000, 5700, -6330, 150, 2.35, 1980},
    {Commuter, 0x336186, 4620, 1390, 8940, 2980, 265, 14.3, 2513},
    {Racing, 0x22738b, 4660, 530, 7050, 1160, 146, 3.82, 850},
    {Sloop, 0xf9f6ec, 5030, 2390, 5940, 4130, 148, 2.83, 460},
    {Sloop, 0x3f5c78, 7180, 5720, 9570, 4260, 176, 2.9, 2505},
    {Sloop, 0xf2f2f1, -3340, -3380, -2770, -4110, 110, 3.2, 2110},
    {Racing, 0x226488, -4340, -3390, -4980, -3450, 82, 3.58, 553},
    {Sloop, 0x335b6c, -4340, -2440, -5390, -2440, 58, 2.71, 2280},
};
} // namespace

std::vector<Landmark> watercraft() {
    std::vector<Landmark> meshes(Count);
    for (uint32_t i = 0; i < Count; i++) {
        Yard yard;
        switch (i) {
        case Sloop:
        case Racing:
            yard.sailing(i == Racing);
            break;
        case Motor:
            yard.motor();
            break;
        case Excursion:
        case Commuter:
            yard.ferry(i == Commuter);
            break;
        case Freighter:
            yard.freighter();
            break;
        }
        meshes[i] = std::move(yard.mesh);
    }
    return meshes;
}

std::vector<Vehicle> sail(double seconds) {
    if (!std::isfinite(seconds))
        return {};
    std::vector<Vehicle> boats;
    boats.reserve(std::size(routes) + 2);
    for (auto& route : routes)
        boats.push_back(route.at(seconds));
    boats.push_back({6650, 0, 3220, .34f, 0, 0x203144, Freighter});
    boats.push_back({7740, 0, 6210, .59f, 0, 0x316b7e, Freighter});
    return boats;
}
} // namespace frog
