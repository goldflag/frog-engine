#include "park_details.hpp"
#include "fountains.hpp"
#include <array>

namespace frog::park {
namespace {
constexpr Paint pavement{0x925b54, tilework}, slate{0x66564c}, chalk{0x01d5bc98, tilework},
    graniteRim{0x019f8975, tilework}, lightRim{0x01bda794, tilework}, pool{0x597768, lagoon},
    pedestal{0x493f39, weathered}, verdigris{0x40525d54}, patina{0x50576057}, casting{0x50414a44},
    polished{0x506d7462}, ochre{0xcd9c5c};
constexpr double plaza = .627, water = .828, promenade = .854, terraceOffset = 65.;

// Smooth bronze skin. Share the vertices between rings, using the
// derivatives of the actual surface, including the folds in the cloth.
template <typename Surface> void bronzeLoft(Builder& b, Paint paint, int rows, int sides, Surface at) {
    std::vector<Vec3> p;
    p.reserve(rows * sides);
    for (int j = 0; j < rows; j++)
        for (int i = 0; i < sides; i++)
            p.push_back(at(j, 2 * pi * i / sides));
    auto& mesh = b.meshes.back();
    uint32_t first = uint32_t(mesh.vertices.size());
    for (int j = 0; j < rows; j++) {
        for (int i = 0; i < sides; i++) {
            int k = j * sides + i;
            int left = i == 0 ? k + sides - 1 : k - 1, right = i + 1 == sides ? k - sides + 1 : k + 1;
            auto dh = p[j == rows - 1 ? k : k + sides] - p[j == 0 ? k : k - sides];
            auto n = unit(cross(p[right] - p[left], dh));
            b.vertex(p[k], n, 0., 0., paint);
            if (j) {
                auto a = first + k, c = first + right;
                mesh.indices.insert(mesh.indices.end(), {a - sides, c - sides, c, c, a, a - sides});
            }
        }
    }
}
void form(Builder& b, Vec3 center, Vec3 half, Paint p, int sides = 8) {
    bronzeLoft(b, p, 7, sides, [&](int j, double t) {
        double a = (j - 3) * .521;
        return center + Vec3{std::cos(a) * std::cos(t) * half.x, std::sin(a) * half.y,
                             -std::cos(a) * std::sin(t) * half.z};
    });
}
void limb(Builder& b, Vec3 from, Vec3 to, double thickness, Paint p) {
    auto dir = unit(to - from);
    auto ex = std::abs(dir.x) > .9 ? unit(cross(dir, south)) : unit(cross(dir, east));
    auto ez = cross(ex, dir);
    bronzeLoft(b, p, 5, 8, [&](int j, double t) {
        constexpr double width[]{.13, .88, 1., .84, .11};
        return from + (to - from) * (.28 * j - .06) +
               (ex * std::cos(t) - ez * std::sin(t)) * (thickness * width[j]);
    });
}
void wing(Builder& b, double sign) {
    auto point = [&](double u, double y, double z) { return Vec3{u * sign, y, z}; };
    auto shoulder = point(.217, 8.11, -.13);
    auto joint = point(.39, 8.47, -.264);
    auto knuckle = point(.74, 8.54, -.32);
    limb(b, shoulder, joint, .102, patina);
    limb(b, joint, knuckle, .12, casting);
    // Overlapping primaries spread outward from the bent wing. A second
    // rank of shorter, rounded coverts fills the shoulder.
    for (int row = 0; row < 2; row++) {
        for (int i = 0; i < 14; i++) {
            double u = i / 13.;
            auto root = point(.24 + .49 * u, 8.16 + .34 * std::sqrt(u), -.176 - .18 * u + .056 * row);
            auto tip = point(.46 + 1.045 * u, 7.95 + .64 * std::sqrt(u), -.28 - .32 * u);
            if (row)
                tip = root + (tip - root) * .54 + south * .055;
            auto side = unit(cross(south, tip - root)) * (.101 * sign);
            auto m = root + (tip - root) * .52;
            auto ridge = south * (row ? .041 : .049);
            auto a = m - side, c = m + side;
            auto p = tint(row ? polished : patina, .76 + .19 * (i % 2));
            for (auto h : {ridge, ridge * (-1.)}) {
                if ((sign < 0.) != (h.z < 0.))
                    std::swap(a, c);
                b.quad(root, a, tip, m + h, p);
                b.quad(root, m + h, tip, c, tint(p, 1.14));
                if ((sign < 0.) != (h.z < 0.))
                    std::swap(a, c);
            }
        }
    }
}
void angel(Builder& b) {
    for (double sign : {-1., 1.})
        wing(b, sign);
    struct Fold {
        double y, x, z, w, d, ruffle;
    };
    constexpr Fold profile[]{{6.796, .024, .015, .195, .159, .012},  {6.845, .024, -.016, .316, .246, .033},
                             {6.937, .032, -.068, .349, .311, .063}, {7.136, .017, -.041, .317, .292, .047},
                             {7.317, .024, .005, .296, .281, .031},  {7.528, .032, -.012, .276, .226, .028},
                             {7.714, .026, .011, .243, .188, .024},  {7.858, .018, .0, .197, .148, .016},
                             {7.903, .006, .003, .169, .146, .009},  {7.976, -.005, .002, .215, .166, .019},
                             {8.078, -.022, .019, .252, .174, .012}, {8.175, -.031, .0, .265, .148, .013},
                             {8.222, -.03, -.007, .2, .125, .012},   {8.273, -.023, .012, .088, .092, .004}};
    bronzeLoft(b, patina, int(std::size(profile)), 56, [&](int j, double t) {
        auto [y, x, z, w, d, r] = profile[j];
        double a = t + .32 * std::sin(5. * y) + .19 * std::sin(2. * t + 6. * y);
        double dr = r * (.82 * std::sin(12. * a) + .33 * std::sin(17. * a + .32));
        y += .044 * std::sin(3. * a + .6) * smooth(7.55, 6.95, y);
        return Vec3{x + (w + dr) * std::cos(t), y, z - (d + dr) * std::sin(t)};
    });
    for (double sign : {-1., 1.}) {
        limb(b, {.071 * sign, 6.721, .022}, {.09 * sign, 6.93, .015}, .063, patina);
        form(b, {.073 * sign, 6.725, .079}, {.056, .043, .103}, polished);
        auto shoulder = Vec3{.225 * sign, 8.136, -.003};
        auto elbow = Vec3{.342 * sign, 7.91, .08};
        auto wrist = sign < 0 ? Vec3{-.414, 7.865, .392} : Vec3{.347, 7.809, .276};
        limb(b, shoulder, elbow, .117, patina);
        limb(b, elbow, wrist, .069, casting);
        form(b, wrist, {.061, .043, .089}, polished);
        if (sign < 0.)
            for (int i = 0; i < 4; i++)
                b.tube(wrist + east * (.022 * (i - 1.5)), wrist + Vec3{.028 * (i - 1.86), -.018, .127}, .012,
                       patina, 5, true);
    }
    // The left hand carries a lily. The right hand blesses the pool.
    auto stem = Vec3{.342, 7.64, .295};
    b.tube(stem, stem + Vec3{.077, .651, .03}, .015, polished, 6);
    for (int i = 0; i < 6; i++) {
        auto c = stem + Vec3{.01 * i, .092 * i, 0};
        auto tip = c + Vec3{.11 * std::cos(i * 3.), .12, .076};
        limb(b, c, tip, .031, polished);
    }
    limb(b, {-.012, 8.186, .014}, {-.041, 8.421, .047}, .078, patina);
    form(b, {-.054, 8.463, .064}, {.118, .157, .127}, polished, 14);
    form(b, {-.026, 8.528, .017}, {.144, .141, .132}, casting, 14);
    form(b, {.085, 8.535, -.072}, {.083, .086, .081}, patina);
    for (int i = 0; i < 9; i++) {
        auto p = ring(-.6 - .26 * i, .115) + Vec3{-.038, 8.54, .029};
        form(b, p, {.047, .057, .052}, tint(patina, .84 + .13 * (i % 3)), 6);
    }
    form(b, {-.109, 8.435, .174}, {.026, .039, .023}, polished);
    for (double side : {-1., 1.})
        form(b, {-.094 + side * .047, 8.473, .165 + side * .018}, {.028, .009, .009}, casting, 6);
}
void cherub(Builder& b, double a) {
    Vec3 dir = ring(a), across = ring(a + pi / 2.);
    auto p = dir * .414;
    form(b, p + up * 4.968, {.165, .237, .171}, patina);
    form(b, p + up * 5.271 + dir * .061, {.124, .144, .126}, polished);
    form(b, p + up * 5.353 + dir * .019, {.144, .099, .13}, casting);
    for (double side : {-1., 1.}) {
        auto start = p + across * (.078 * side);
        auto knee = start + up * 4.689 + dir * (side > 0. ? .114 : .052);
        limb(b, start + up * 4.914, knee, .089, casting);
        limb(b, knee, start + up * 4.452, .064, patina);
        auto elbow = start + up * (5.098 + .163 * side) + across * (side * .157);
        limb(b, start + up * 5.091, elbow, .066, patina);
        limb(b, elbow, elbow + up * (.183 * side) + across * (side * .12), .046, patina);
    }
}
void fountainCore(Builder& b, Grain& random) {
    turn(b, {}, pedestal,
         {{2.404, plaza},
          {2.422, 1.452},
          {2.463, 1.495},
          {2.391, 1.585},
          {2.276, 1.639},
          {2.236, 1.73},
          {2.044, 1.928},
          {1.773, 2.005},
          {1.664, 2.13},
          {1.583, 2.19},
          {.968, 2.224},
          {.968, 3.317}},
         8);
    turn(b, {}, verdigris,
         {{1.36, 3.181},
          {1.898, 3.238},
          {2.23, 3.327},
          {2.556, 3.478},
          {2.691, 3.732},
          {2.69, 3.811},
          {2.74, 3.854},
          {2.74, 3.933},
          {2.643, 3.95},
          {.73, 3.937}},
         8);
    turn(b, {}, pool, {{2.53, 3.96}, {.671, 3.96}}, 56);
    for (int i = 0; i < 16; i++) {
        auto d = ring(i * pi / 8.);
        auto post = d * (i % 2 ? 1.418 : 1.531);
        turn(b, post, verdigris,
             {{.202, 2.126},
              {.199, 2.225},
              {.128, 2.281},
              {.093, 2.347},
              {.095, 3.031},
              {.153, 3.11},
              {.192, 3.139},
              {.204, 3.227}},
             8);
        if (i % 2)
            continue;
        Vec3 nozzle = d * 2.692 + up * 3.9;
        form(b, nozzle, {.11, .165, .11}, patina);
        for (int k = 0; k < 7; k++) {
            auto point = nozzle + ring(random() * 2 * pi, .039);
            auto end = d * (3.211 + .26 * random()) + up * water + ring(random() * 2 * pi, .098);
            cascade(b, point, end, .79, .018 + .014 * random(), uint8_t(random() * 255));
        }
    }
    turn(b, {}, pedestal,
         {{.963, 3.921},
          {.92, 4.128},
          {.791, 4.189},
          {.852, 4.224},
          {.842, 4.341},
          {.731, 4.394},
          {.58, 4.424},
          {.25, 4.462}},
         8);
    turn(b, {}, verdigris,
         {{.56, 4.446},
          {.51, 4.501},
          {.312, 4.56},
          {.304, 5.78},
          {.496, 5.869},
          {.946, 5.939},
          {1.302, 6.046},
          {1.343, 6.173},
          {1.302, 6.246},
          {1.07, 6.334},
          {.55, 6.402},
          {.336, 6.622},
          {.232, 6.696},
          {.036, 6.715}},
         36);
    for (int i = 0; i < 4; i++)
        cherub(b, pi * .5 * i - pi * .27);
    for (int i = 0; i < 163; i++) {
        double a = 2 * pi * (i + .43 * random()) / 163.;
        auto d = ring(a);
        cascade(b, d * 1.316 + up * 6.188, d * (1.425 + .103 * random()) + up * 3.93, .545,
                .008 + .008 * random(), uint8_t(i), 7, random() > .47 ? 0xc6d5da : 0x94aea9);
    }
    angel(b);
}

// Granite seat wall and split banner standards on the lake side.
void standard(Builder& b, Vec3 root) {
    turn(b, root, graniteRim,
         {{.58, 0}, {.48, .28}, {.34, .31}, {.281, 1.37}, {.352, 1.41}, {.34, 1.53}, {.08, 1.54}}, 8);
    turn(b, root, bronze,
         {{.19, 1.5}, {.152, 1.85}, {.096, 2.04}, {.033, 9.44}, {.068, 9.49}, {.053, 9.584}, {.006, 9.66}},
         8);
    b.tube(root + Vec3{-.996, 8.412, 0}, root + Vec3{.996, 8.412, 0}, .028, bronze);
    for (double sign : {-1., 1.}) {
        b.tube(root + up * 9.048, root + Vec3{sign * .86, 8.412, 0}, .012, bronze, 5);
        auto corner = root + east * (sign * .793) + up * 8.393;
        auto tip = root + Vec3{.42 * sign - .21, 4.94, .203};
        auto inner = root + up * 8.393;
        auto split = root + Vec3{-.16, 5.922, .41};
        b.quad(corner, inner, split, tip, {0xead585});
        b.quad(corner, tip, tip - east * (sign * .058) + south * .004, corner - east * (sign * .057), ochre);
    }
}
void lilyPad(Builder& b, Vec3 center, Grain& random) {
    for (int j = 0; j < 9; j++) {
        double a = random() * 2. * pi;
        auto root = center + ring(a, .65 * random());
        double rise = .42 * std::pow(random(), 4);
        auto size = .13 + .102 * random();
        auto p = root + up * (.018 + .023 * random() + rise);
        auto rank = uint32_t(88. + 146. * random()) << 24u;
        if (rise > .07)
            b.tube(root, p, .011, {rank | 0x5e7e39u, creeper}, 4);
        Paint green = tint({rank | 0x576e36u, creeper}, .69 + .65 * random());
        for (int k = 0; k < 7; k++) {
            auto edge = [&](int m) {
                auto d = ring(a + 2. * pi * m / 7.7, size);
                return p + d + up * (.028 + .028 * random() + 1.71 * d.x * rise);
            };
            b.triangle(p, edge(k), edge(k + 1), green);
        }
    }
}
void plazaFloor(Builder& b) {
    // The landing bulges toward the lake between the stone seats.
    constexpr int steps = 92;
    constexpr double rim = 25.729;
    turn(b, {}, pavement, {{rim, plaza}, {.01, plaza}}, steps);
    turn(b, {}, graniteRim, {{rim, -1.69}, {rim, plaza}}, steps);
    for (int i = 0; i < 8; i++) {
        auto d = ring(pi / 8. + i * pi / 4.);
        auto u = cross(up, d);
        for (double side : {-1., 1.})
            b.panel(d * 20.324 + u * (.371 * side) + up * (plaza + .013), d * 4.686, u * .158, chalk);
    }
    for (double r : {15.58, 24.63, 25.6})
        turn(b, {}, chalk, {{r, plaza + .014}, {r - (r > 23. ? .59 : .34), plaza + .014}}, steps);
    b.box({-1.09, -.182, 12.856}, 47.6, 1.553, 25.72, graniteRim);
    b.panel({-1.09, plaza - .012, 12.856}, south * 12.856, east * 23.8, pavement);
    for (double side : {-1., 1.}) {
        auto p = Vec3{11.71 * side, plaza, -22.79};
        b.box({13.82 * side, -.67, -10.94}, 20.18, 2.51, 23.67, graniteRim);
        b.panel({13.82 * side, plaza - .021, -10.94}, south * 11.83, east * 10.09, pavement);
        b.box(p + Vec3{6. * side, .213, .24}, 11.88, .483, .7, graniteRim);
        b.box(p + Vec3{6. * side, .458, .24}, 11.99, .118, .74, lightRim);
        standard(b, {18.56 * side, plaza, -11.22});
        for (int i = 0; i < 4; i++) {
            auto o = p + Vec3{side * (i * 3.78 + .12), .32, .35};
            b.box(o, .92, .731, .921, graniteRim);
            b.taper(o + up * .341, o + up * .547, 1.04, 1.04, .77, .77, lightRim);
        }
    }
    for (int i = 0; i < 12; i++) {
        auto seat = [](int j) { return up * (plaza + .228) + ring(pi / 2. + (j - 6) * .079, 25.24); };
        auto a = seat(i), c = seat(i + 1);
        b.beam(a, c, .674, .522, graniteRim);
        b.beam(a + up * .259, c + up * .259, .726, .114, lightRim);
    }
}
} // namespace

void fountain(Builder& b) {
    Grain random{1873};
    plazaFloor(b);
    turn(b, {}, graniteRim,
         {{15.362, plaza},
          {15.311, .796},
          {15.081, .797},
          {15.07, .891},
          {14.82, .907},
          {14.81, 1.17},
          {14.79, 1.216},
          {14.225, 1.216},
          {14.19, 1.171},
          {14.19, .697}},
         88);
    turn(
        b, {}, lightRim,
        {{14.862, 1.102}, {14.88, 1.189}, {14.843, 1.231}, {14.176, 1.231}, {14.157, 1.179}, {14.161, 1.114}},
        88);
    turn(b, {}, {0x01557462, lagoon}, {{14.239, water}, {2.059, water}}, 88);
    fountainCore(b, random);
    for (int i = 0; i < 24; i++) {
        auto p = ring(2. * pi * i / 24. + random() * .188, 4.83 + 7.72 * random());
        lilyPad(b, p + up * water, random);
    }
}

namespace {
// Local z runs from the fountain towards the Mall. Long stairs on
// either side rise to the upper drive. A second staircase starts on
// the far side of the underpass and meets the avenue of elms.
constexpr double upper = 6.732, portal = 52.08, rear = 82.93;
constexpr Paint darkGold{0x01986943, tilework}, sand{0x01c6a475, tilework}, brown{0x01ab875d, tilework},
    reveal{0x01a6825b, tilework}, rim{0x01d6b78d, tilework}, volute{0x01c5996c, tilework},
    tile{0xd2b080, tilework}, mural{0x8f8574, tilework}, paving{0x01c5a583, tilework},
    newel{0x01d0b58e, tilework};
struct Stair {
    double z0, z1, y0, y1;
    int steps;
    double height(double z) const {
        auto t = std::clamp((z - z0) / (z1 - z0), 0., 1.);
        return std::lerp(y0, y1, std::ceil(t * steps) / steps);
    }
    void build(Builder& b, double x, double width) const {
        double rise = (y1 - y0) / steps, run = (z1 - z0) / steps;
        strip(b, x, width, z0, z1, y0 - .03, y1 - .03, 5.98, brownstone);
        b.box({x, (y1 - 1.) * .5, z1}, width, y1 + .958, .052, stone);
        for (int i = 0; i < steps; i++) {
            double z = z0 + run * i;
            double h = y0 + rise * i;
            b.box({x, h + rise * .42, z + run * .5}, width, rise * 1.15, run + .001,
                  tint(paving, 1. - .018 * (i % 3)));
            b.box({x, h + rise - .023, z + .067}, width + .005, .05, .146, rim);
        }
    }
};
constexpr Stair westLow{39.52, 48.51, promenade, 3.71, 18}, westHigh{53.07, 60.62, 3.71, upper, 18},
    mallLow{86.96, 93.11, promenade, 3.63, 17}, mallHigh{97.9, 105.92, 3.63, upper, 19};
void capstone(Builder& b, Vec3 p, bool lantern = false) {
    b.box(p + up * .673, .99, 1.478, .99, brown);
    b.box(p + up * .10, 1.12, .243, 1.12, rim);
    b.box(p + up * 1.314, 1.093, .083, 1.093, reveal);
    b.box(p + up * 1.406, 1.142, .118, 1.142, sandstone);
    b.taper(p + up * 1.459, p + up * 1.753, 1.107, 1.107, .58, .58, volute);
    b.box(p + up * 1.793, .61, .09, .61, newel);
    for (int i = 0; i < 4; i++) {
        auto u = ring(i * pi * .5), v = cross(up, u);
        auto face = p + up * .766 + u * .499;
        b.panel(face, v * .377, up * .46, reveal);
        b.panel(face + u * .012, v * .312, up * .406, newel);
        auto tip = face + up * .225 + u * .086;
        b.triangle(tip, face - v * .162 + u * .021, face + v * .162 + u * .021, sand);
        b.triangle(face + u * .12 - up * .217, face + v * .151 + u * .021, face - v * .151 + u * .021, brown);
    }
    if (lantern) {
        b.tube(p + up * 1.8, p + up * 2.19, .061, bronze, 8);
        b.taper(p + up * 2.171, p + up * 2.204, .34, .34, .39, .39, charcoal);
        b.box(p + up * 2.407, .285, .41, .285, {0xf0c694, lamp});
        b.taper(p + up * 2.619, p + up * 2.814, .452, .452, .052, .052, charcoal);
        for (double x : {-.151, .151})
            for (double z : {-.151, .151})
                b.box(p + Vec3{x, 2.41, z}, .023, .44, .023, charcoal);
    } else {
        b.taper(p + up * 1.814, p + up * 1.951, .398, .398, .104, .104, sand);
    }
}
// The quatrefoil is a void through the baluster. Both shaded and
// sunlit faces meet the same stone reveal, including on the slopes.
void parapet(Builder& b, Vec3 a, Vec3 c) {
    double run = length(c - a);
    b.beam(a + up * .121, c + up * .121, .61, .29, brown);
    b.beam(a + up * .254, c + up * .254, .532, .082, rim);
    b.beam(a + up * .921, c + up * .921, .524, .068, brown);
    b.beam(a + up * 1.014, c + up * 1.014, .603, .142, newel);
    auto cells = int(std::ceil(run / .934));
    auto stride = (c - a) * (1. / cells);
    auto offset = unit(cross(up, stride)) * .162;
    for (int i = 0; i < cells; i++) {
        auto p = a + stride * (i + .5) + up * .59;
        if (std::abs(stride.y) > .12) {
            auto start = p - stride * .5, end = p + stride * .5;
            b.beam(start, end, .392, .781, sand);
            for (double sign : {-1., 1.}) {
                b.panel(p + offset * (sign * 1.25), stride * (.416 * sign), up * .221, reveal);
                b.panel(p + offset * (sign * 1.31), stride * (.353 * sign), up * .167, sandstone);
            }
            continue;
        }
        auto point = [&](int k, bool inner) {
            double t = k * pi / 8.;
            double x = std::cos(t), y = std::sin(t);
            double width = inner ? .242 + .07 * std::cos(4. * t) : .5 / std::max(std::abs(x), std::abs(y));
            return p + (stride * x + up * (.662 * y)) * width;
        };
        for (int k = 0; k < 16; k++) {
            auto r = point(k, false), s = point(k + 1, false), u = point(k, true), v = point(k + 1, true);
            b.quad(s + offset, r + offset, u + offset, v + offset, sand);
            b.quad(r - offset, s - offset, v - offset, u - offset, sand);
            b.quad(v + offset, u + offset, u - offset, v - offset, reveal);
        }
    }
}
void apron(Builder& b) {
    // Two shallow concentric steps follow the edge of the circular plaza.
    constexpr double a0 = 26.014, a1 = 26.54, edge = 11.54;
    auto point = [](double x, double radius, double y) {
        return Vec3{x, y, std::sqrt(radius * radius - x * x)};
    };
    for (int i = 0; i < 32; i++) {
        double x0 = edge * (i - 16) / 16., x1 = edge * (i - 15) / 16.;
        auto section = [&](double ra, double ya, double rb, double yb, Paint p) {
            auto a = point(x0, ra, ya), c = point(x1, ra, ya), d = point(x0, rb, yb), e = point(x1, rb, yb);
            b.quad(a, d, e, c, p);
        };
        section(a0, plaza - .018, a0, plaza + .084, slate);
        section(a0, plaza + .084, a1, plaza + .084, rim);
        section(a1, plaza + .084, a1, promenade, graniteRim);
        section(a1, promenade, 26.91, promenade, rim);
        section(26.91, promenade, 27.39, promenade, pavement);
        section(27.39, promenade, 27.62, promenade, rim);
        b.quad(point(x0, 27.62, promenade), {x0, promenade, 28.1}, {x1, promenade, 28.1},
               point(x1, 27.62, promenade), pavement);
    }
    b.box({0, .22, 33.89}, 47.62, 1.171, 11.61, stone);
    b.panel({0, promenade, 33.89}, south * 5.79, east * 23.814, pavement);
    b.box({0, .229, 45.876}, 23.273, 1.16, 12.616, brown);
    b.panel({0, promenade, 45.826}, south * 6.146, east * 11.63, pavement);
    auto center = Vec3{0, promenade + .021, 38.868};
    turn(b, center, chalk, {{3.117, 0}, {1.681, 0}}, 52);
    for (int i = 0; i < 8; i++) {
        auto p = center + ring(i * pi / 4., 2.458) + up * .013;
        turn(b, p, slate, {{.323, 0}, {.01, 0}}, 16);
    }
    turn(b, center, slate, {{.251, .023}, {.004, .023}}, 18);
    for (double side : {-1., 1.}) {
        auto x = side * 17.648;
        b.box({x, .236, 25.36}, 12.274, 1.163, 5.57, brown);
        b.panel({x, promenade, 25.36}, south * 2.746, east * 6.143, pavement);
        b.box({x, .716, 22.406}, 12.326, .215, .564, chalk);
        for (double u : {12.116, 12.609, 22.875, 23.363}) {
            b.panel({side * u, promenade + .027, 31.182}, south * 8.057, east * .129, chalk);
            b.panel({side * u, promenade + .013, 25.47}, south * 2.681, east * .197, chalk);
        }
        for (double u : {13.1, 21.72})
            capstone(b, {side * u, promenade, 22.275});
        parapet(b, {side * 13.52, promenade, 22.275}, {side * 21.34, promenade, 22.275});
    }
}
void vault(Builder& b, Vec3 center, Vec3 front, double radius, bool open) {
    auto right = cross(up, front);
    int segments = open ? 20 : 16;
    auto arc = [&](int j, double lip, double depth) {
        auto a = pi * j / segments;
        return center + right * ((radius + lip) * std::cos(a)) + up * ((radius + lip) * std::sin(a)) +
               front * depth;
    };
    for (int j = 0; j < segments; j++) {
        auto strip = [&](double u, double v, double w, double h, Paint p) {
            auto a = arc(j, u, v), c = arc(j + 1, u, v), d = arc(j + 1, w, h), e = arc(j, w, h);
            b.quad(a, e, d, c, p);
        };
        if (open)
            strip(0., -.318, 0., .05, reveal);
        strip(0., .05, .081, .105, brown);
        strip(.081, .105, .115, .162, rim);
        strip(.115, .162, .154, .16, newel);
        strip(.154, .16, .19, .064, reveal);
        strip(.19, .064, .284, .092, volute);
        strip(.284, .092, .304, .148, rim);
        strip(.304, .148, .371, .141, newel);
        strip(.371, .141, .394, .0, reveal);
        auto a = arc(j, .39, 0.), c = arc(j + 1, .39, 0.);
        b.quad(c, a, {a.x, 6.264, a.z}, {c.x, 6.264, c.z}, tint(sand, .982 + .021 * (j % 2)));
    }
}
void column(Builder& b, Vec3 p, double size) {
    b.box(p + up * 1.049, .868 * size, .445, .868 * size, sand);
    b.box(p + up * 1.318, .913 * size, .101, .913 * size, brown);
    b.box(p + up * 3.271, .968 * size, .125, .968 * size, rim);
    turn(b, p, sandstone,
         {{.405 * size, 1.337},
          {.428 * size, 1.467},
          {.329 * size, 1.491},
          {.324 * size, 2.97},
          {.377 * size, 3.016},
          {.362 * size, 3.07},
          {.44 * size, 3.18},
          {.488 * size, 3.217}});
    for (int i = 0; i < 4; i++) {
        auto point = p + ring((2 * i + 1) * pi / 4., .375 * size);
        b.tube(point + up * 1.35, point + up * 3.13, .106 * size, tint(rim, .947), 8);
        b.tube(point + up * 3.02, point + up * 3.194, .159 * size, sand, 8);
    }
}
void portals(Builder& b, double z, double sign) {
    auto normal = south * sign;
    auto outer = Vec3{0, 3.274, z};
    constexpr double depth = .608;
    for (int i = -1; i <= 1; i++) {
        Vec3 p = outer + east * (6.16 * i);
        vault(b, p, normal, 2.456, true);
        vault(b, p - normal * depth, normal * (-1.), 2.456, true);
    }
    for (double u : {-9.24, -3.08, 3.08, 9.24}) {
        Vec3 p{u, 0., z - sign * depth * .5};
        column(b, p, 1.234);
        b.box(p + up * 4.7, .461, 3.129, depth - .007, sand);
        for (double side : {-1., 1.}) {
            auto n = normal * side;
            b.box(p + up * 4.695 + n * .296, .484, 3.115, .134, sand);
            b.box(p + up * 5.916 + n * .37, .211, .645, .119, volute);
        }
    }
    for (double side : {-1., 1.}) {
        auto p = Vec3{side * 10.56, 3.593, z - sign * depth * .5};
        b.box(p, 2.231, 5.412, depth, brown);
        b.box(p + normal * .35, 1.408, 4.231, .209, sand);
        b.box(p + normal * .471, 1.17, 3.982, .081, rim);
        b.box(p + normal * .518, 1.087, 3.866, .019, volute);
    }
    b.box({0, 6.19, z + sign * .066}, 23.746, .163, .353, brown);
    b.box({0, 6.309, z + sign * .087}, 23.846, .142, .429, rim);
    b.box({0, 6.448, z + sign * .116}, 23.924, .161, .492, sand);
    b.box({0, 6.566, z + sign * .173}, 24.036, .093, .648, reveal);
    b.box({0, 6.654, z + sign * .169}, 24.063, .113, .712, rim);
    parapet(b, {-11.83, upper, z}, {11.83, upper, z});
    for (double x : {-11.612, -3.08, 3.08, 11.612})
        capstone(b, {x, upper, z});
}
void arcadeWalls(Builder& b, double side) {
    auto right = side * 9.24;
    b.box({right + side * 1.29, 3.091, 67.505}, 2.589, 6.165, 30.722, brownstone);
    for (int i = 0; i < 7; i++) {
        double z = 54.815 + 4.23 * i;
        auto n = east * (-side);
        auto wall = Vec3{right, 3.279, z} + n * .064;
        vault(b, wall, n, 1.681, false);
        auto face = Vec3{right, 2.691, z} + n * .058;
        b.box(face, .074, 3.132, 3.395, reveal);
        b.box(face + n * .052, .053, 3.016, 3.236, rim);
        b.panel(face + n * .086, south * (side * 1.475), up * 1.18, mural);
        auto arch = wall + up * 1.014 + n * .053;
        b.tube(arch, arch + n * .036, .422, volute, 18, true);
        b.tube(arch, arch + n * .046, .333, reveal, 18, true);
        b.tube(arch, arch + n * .067, .231, sand, 14, true);
        if (i)
            column(b, {right - side * .188, 0., z - 2.115}, .918);
    }
    b.box({right - side * .117, 1.163, 67.5}, .422, .37, 29.55, sand);
    b.box({right - side * .161, 1.402, 67.5}, .502, .108, 29.55, rim);
}
void arcade(Builder& b) {
    portals(b, portal, -1.);
    portals(b, rear, 1.);
    for (double side : {-1., 1.})
        arcadeWalls(b, side);
    b.box({0, .122, 67.42}, 23.639, 1.371, 31.88, stone);
    Grain random{1868};
    for (int row = 0; row < 34; row++) {
        for (int col = 0; col < 18; col++) {
            double x = (col - 8.5) * 1.093;
            double z = portal + (row + .5) * .911;
            auto p = Vec3{x, promenade, z};
            auto color = std::abs(x) > 6.5 && std::abs(x) < 7.84 ? reveal : paving;
            color.rgb = 0x02000000u | (color.rgb & 0xffffffu);
            double shade = .654 + .178 * std::abs(z - 67.) / 15. - .15 * std::pow(std::abs(x) / 9.9, 2.);
            b.panel(p, south * .453, east * .544, tint(color, shade + .148 * random()));
        }
    }
    // Seven by seven Minton tile fields. The suspended cast iron frame
    // groups the panels into three aisles lining up with the portals.
    constexpr double length = 7 * 4.23;
    b.box({0, 6.461, 67.505}, 23.731, .49, 31.02, sand);
    for (int i = 0; i <= 7; i++) {
        double z = 52.7 + 4.23 * i;
        double x = (i - 3.5) * 2.64;
        b.box({0., 6.084, z}, 18.65, .265, .163, darkGold);
        b.box({0., 5.93, z}, 18.65, .066, .09, ochre);
        bool wide = i == 2 || i == 5;
        b.box({x, 6.102, 67.505}, wide ? .214 : .125, .241, length + .225, brown);
        b.box({x, 5.956, 67.505}, wide ? .158 : .071, .084, length + .067, darkGold);
        if (i == 7)
            continue;
        for (int j = 0; j < 7; j++) {
            auto center = Vec3{(j - 3) * 2.64, 6.193, z + 2.115};
            b.panel(center, east * 1.32, south * 2.115, tile);
        }
        if (i % 2 == 0) {
            for (double side : {-1., 1.}) {
                auto center = Vec3{side * 5.234, 5.987, z + 2.05};
                b.tube(center, center + up * .215, .061, darkGold, 8);
                b.box(center - up * .094, .148, .182, .148, {0xffc178, lamp});
            }
        }
    }
}
void stairs(Builder& b, double sign) {
    auto x = 17.597 * sign;
    constexpr double width = 12.265;
    westLow.build(b, x, width);
    westHigh.build(b, x, width);
    b.box({x, 1.777, 50.813}, width, 3.847, 4.567, brownstone);
    b.panel({x, 3.71, 50.79}, south * 2.29, east * 6.13, pavement);
    for (double side : {-1., 1.}) {
        double u = x + side * 5.941;
        if (side == sign) {
            parapet(b, {u, promenade, 21.714}, {u, promenade, 39.52});
            capstone(b, {u, promenade, 21.714});
        }
        for (auto s : {westLow, westHigh}) {
            capstone(b, {u, s.y0, s.z0}, s.z0 > 50.);
            capstone(b, {u, s.y1, s.z1});
            parapet(b, {u, s.y0, s.z0}, {u, s.y1, s.z1});
        }
        parapet(b, {u, 3.71, 48.51}, {u, 3.71, 53.07});
    }
    b.box({sign * 17.62, 3.159, 71.861}, 12.323, 7.072, 22.522, brownstone);
    b.panel({sign * 17.62, upper, 71.826}, south * 11.211, east * 6.136, pavement);
    // The side walls flank the stairs, meeting the low court and
    // continuing past the upper level to the south stair on the Mall.
    for (auto s : {westLow, westHigh}) {
        auto a = Vec3{sign * 11.269, s.y0, s.z0}, c = Vec3{sign * 11.269, s.y1, s.z1};
        strip(b, a.x, .72, s.z0, s.z1, a.y, c.y, 4.221, stone);
        b.beam(a - up * .084, c - up * .084, .826, .181, newel);
        b.beam(a - up * .512, c - up * .512, .785, .059, brown);
    }
    b.box({sign * 11.277, 2.041, 50.821}, .761, 3.426, 4.679, stone);
    b.box({sign * 11.312, 3.345, 94.571}, 4.161, 6.684, 23.578, stone);
    auto a = Vec3{sign * 9.193, upper, 83.04}, c = Vec3{sign * 9.193, upper, 105.82};
    parapet(b, a, c);
    for (int i = 0; i < 5; i++) {
        double z = 85.371 + 4.55 * i;
        capstone(b, {a.x, upper, z}, i == 0);
        b.box({sign * 9.201, 4.191, z}, .242, 3.587, 4.184, reveal);
        b.box({sign * 9.121, 4.191, z}, .219, 3.336, 3.921, newel);
        b.box({sign * 9.041, 4.191, z}, .209, 3.044, 3.616, brown);
        for (int j = 0; j < 8; j++) {
            auto p = Vec3{sign * 8.915, 3.36 + .225 * j, z};
            b.beam(p - up * .605 - south * 1.766, p + up * .605 + south * 1.766, .046, .046, sand);
        }
    }
    b.box({sign * 9.045, 6.036, 94.472}, .518, .228, 22.91, newel);
    b.box({sign * 9.096, 6.541, 94.472}, .473, .293, 22.91, sand);
}
void mall(Builder& b) {
    b.box({0, .149, 84.949}, 18.326, 1.328, 4.201, brown);
    b.panel({0, promenade, 84.954}, south * 2.167, east * 9.149, paving);
    mallLow.build(b, 0, 18.373);
    mallHigh.build(b, 0, 18.373);
    b.box({0., 3.261, 110.131}, 26.23, 6.842, 8.45, brownstone);
    b.panel({0., upper, 110.131}, south * 4.225, east * 13.114, pavement);
    for (double side : {-1., 1.}) {
        b.box({side * 15.337, 3.296, 96.729}, 9.11, 6.776, 28.641, stone);
        b.panel({side * 15.337, upper - .012, 96.729}, south * 14.32, east * 4.556, pavement);
    }
    b.box({0, 1.606, 95.51}, 18.462, 4.012, 4.836, sand);
    b.panel({0, 3.63, 95.51}, south * 2.418, east * 9.227, pavement);
    b.panel({0, upper, 67.505}, south * 15.417, east * 11.886, pavement);
    turn(b, {0, upper + .017, 59.894}, chalk, {{2.892, 0}, {2.28, 0}}, 48);
    turn(b, {0, upper + .018, 59.894}, slate, {{.607, 0}, {.001, 0}}, 22);
    // The drive is a shallow cross-street between two promenades.
    auto p = Vec3{0, upper + .023, 72.54};
    b.panel(p, south * 2.304, east * 24.5, road);
    for (double side : {-1., 1.}) {
        auto curb = p + south * (2.41 * side);
        b.box(curb, 48.942, .115, .281, graniteRim);
        b.panel(curb + south * (.516 * side), south * .209, east * 23.61, chalk);
    }
}
} // namespace

void terrace(Builder& b) {
    auto origin = b.origin;
    b.origin = origin - b.rotate(south * terraceOffset);
    apron(b);
    arcade(b);
    for (double side : {-1., 1.})
        stairs(b, side);
    mall(b);
    b.origin = origin;
}
std::optional<double> terraceWalk(double x, double z) {
    auto r = std::hypot(x, z);
    if (r < 14.19)
        return water;
    if (r < 14.88)
        return 1.231;
    if (r < 25.73 || (std::abs(x) < 23.8 && z > -22.73 && z < 0.))
        return plaza;
    auto u = std::abs(x + 1.09);
    if (u > 23.731 || z < 0.)
        return {};
    if (z < 22.382 || (u < 11.56 && std::hypot(u, z) < 26.12))
        return plaza;
    if (z > 105.89 && z < 114.35 && u < 13.11)
        return upper;
    if (z < westLow.z0)
        return promenade;
    if (u > 11.56) {
        if (z < westLow.z1)
            return westLow.height(z);
        if (z < westHigh.z1)
            return westHigh.height(z);
        if (z <= 83. || (z < 111. && u < 19.86))
            return upper;
        return {};
    }
    if (z < portal)
        return promenade;
    if (u > 9.15)
        return z < 106. ? std::optional<double>{upper} : std::nullopt;
    if (z < mallLow.z0)
        return promenade;
    if (z < mallLow.z1)
        return mallLow.height(z);
    if (z <= mallHigh.z1)
        return mallHigh.height(z);
    return {};
}
} // namespace frog::park
