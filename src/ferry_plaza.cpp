#include "ferry_plaza.hpp"
#include "mesh_builder.hpp"
#include <array>

namespace frog::architecture {
namespace {
constexpr Paint darkRock{0x555353, ashlar}, granite{0x938e88, ashlar}, lightRock{0xbab5ab, ashlar},
    seal{0x463f38};
constexpr Paint alloy{0xa39e91, steel}, satin{0xd6d2c7, steel}, bronze{0x695448, steel},
    dark{0x373532, steel};
constexpr Vec3 across{1, 0, 0}, inland{0, 0, 1};

// Octagons specified by apothem to match the paving, with true horizontal
// treads and bevels on the seats and the metalwork above the stone drum.
Vec3 corner(int i, double size) {
    return ring((i + .5) * pi / 4, size / .9238795325);
}
void course(Builder& b, Vec3 p, double low, double high, double a, double c, Paint paint, bool top = false) {
    auto bottom = p + up * low, cap = p + up * high;
    for (int i = 0; i < 8; i++) {
        b.quad(bottom + corner(i, a), bottom + corner(i + 1, a), cap + corner(i + 1, c), cap + corner(i, c),
               paint);
        if (top)
            b.triangle(cap, cap + corner(i, c), cap + corner(i + 1, c), paint);
    }
}

// The two 65 ft Millennium Lights and their compass-rose plinths.
void millennium(Builder& b, Vec3 p) {
    for (int i = 0; i < 4; i++) {
        double y = .16 * i, a = 6.18 - .314 * i;
        course(b, p, i ? y : -.64, y + .135, a, a, darkRock);
        course(b, p, y + .135, y + .16, a, a - .017, granite, true);
    }
    auto top = p + up * .645;
    for (int i = 0; i < 8; i++) {
        auto mid = ring(i * pi / 4., 4.82);
        auto left = corner(i - 1, 2.65), right = corner(i, 2.65);
        auto outerLeft = corner(i - 1, 4.93), outerRight = corner(i, 4.93);
        b.triangle(top + left, top + mid, top + right, darkRock);
        b.triangle(top + left, top + outerLeft, top + mid, lightRock);
        b.triangle(top + right, top + mid, top + outerRight, lightRock);
        auto inner = ring(i * pi / 4., 1.62);
        b.triangle(top, top + left, top + inner, lightRock);
        b.triangle(top + inner, top + left, top + right, lightRock);
        b.triangle(top, top + inner, top + right, darkRock);
    }
    course(b, p, .60, .68, 2.19, 2.23, seal);
    course(b, p, .68, 1.105, 2.23, 2.23, granite);
    course(b, p, 1.105, 1.16, 2.23, 2.17, lightRock, true);
    course(b, p, 1.13, 1.62, 1.54, 1.54, darkRock, true);
    course(b, p, 1.58, 1.73, 1.40, 1.26, granite);
    for (int i = 0; i < 6; i++) {
        double y = 1.73 + .77 * i;
        course(b, p, y, y + .026, 1.25, 1.25, seal);
        course(b, p, y + .026, y + .77, 1.264, 1.264,
               i % 3 == 1 ? Paint{0xaba69e, ashlar} : Paint{0xb0aca4, ashlar}, i == 5);
    }
    for (int i = 0; i < 8; i++) {
        auto n = ring(i * pi / 4), right = cross(up, n);
        for (double x : {-.188, .188})
            b.panel(p + n * 1.269 + right * x + up * 4.04, right * .008, up * 2.31, seal);
    }
    course(b, p, 6.35, 6.53, 1.08, 1.08, dark, true);
    course(b, p, 6.52, 6.86, 1.10, .83, satin, true);
    b.tube(p + up * 6.83, p + up * 10.8, .54, dark, 16);
    for (int i = 0; i < 10; i++) {
        auto offset = p + ring(i * pi / 5, .54);
        b.tube(offset + up * 6.91, offset + up * 10.74, .131, i % 2 ? alloy : satin, 8);
    }
    for (double y : {6.85, 10.61}) {
        b.tube(p + up * y, p + up * (y + .18), .766, satin, 20, true);
        b.tube(p + up * (y + .18), p + up * (y + .225), .69, dark, 20, true);
    }
    course(b, p, 10.83, 11.45, .64, .56, alloy, true);
    course(b, p, 11.43, 11.65, .68, .68, dark, true);
    b.tube(p + up * 11.56, p + up * 14.7, .18, alloy, 8);
    for (int i = 0; i < 4; i++) {
        auto d = ring((i + .5) * pi * .5);
        b.beam(p + up * 11.56 + d * .45, p + up * 14.85 + d * 1.36, .34, .24, alloy);
    }
    b.box(p + up * 14.80, 2.61, .21, 2.61, dark);
    b.taper(p + up * 14.89, p + up * 15.35, 2.47, 2.47, 2.47, 2.47, bronze);
    b.taper(p + up * 15.35, p + up * 17.17, 2.68, 2.68, 4.39, 4.39, alloy);
    b.box(p + up * 17.21, 4.55, .115, 4.55, satin);
    b.box(p + up * 17.286, 4.30, .045, 4.30, dark);
    for (int i = 0; i < 4; i++) {
        auto d = ring(i * pi / 2), right = cross(up, d);
        for (double side : {-1., 0., 1.})
            b.beam(p + up * 15.33 + d * 1.356 + right * (1.34 * side),
                   p + up * 17.17 + d * 2.216 + right * (2.20 * side), .063, .057, dark);
        b.tube(p + up * 17.26 + d * 1.2, p + up * 17.41 + d * 1.2, .34, iron, 12, true);
    }
    b.tube(p + up * 17.29, p + up * 20.05, .039, satin, 8, true);
}

// Granite spheres along the curve of the plaza. The partial bottom ring
// sits below the DEM. Share normals across each meridian and the top.
void bollard(Builder& b, Vec3 center) {
    constexpr int n = 20, m = 14;
    auto& mesh = b.meshes.back();
    auto idx = uint32_t(mesh.vertices.size());
    for (int i = 0; i < m; i++) {
        double a = -1.30 + (pi * .5 + 1.30) * i / m;
        for (int j = 0; j < n; j++) {
            auto normal = ring(2 * pi * j / n, std::cos(a)) + up * std::sin(a);
            b.vertex(center + normal * .45, normal, j * .141, i * .092, lightRock);
        }
    }
    b.vertex(center + up * .45, up, 0, 1.29, lightRock);
    for (int i = 0; i < m; i++)
        for (int j = 0; j < n; j++) {
            auto a = idx + n * i + j, c = idx + n * i + ((j + 1) % n);
            if (i + 1 == m)
                mesh.indices.insert(mesh.indices.end(), {a, c, idx + n * m});
            else
                mesh.indices.insert(mesh.indices.end(), {a, c, c + n, a, c + n, a + n});
        }
}

void twinLamp(Builder& b, Vec3 p) {
    auto pole = [&](double low, double high, double radius, Paint paint) {
        b.tube(p + up * low, p + up * high, radius, paint, 10, true);
    };
    pole(-.35, .19, .315, whiteSteel);
    pole(.19, .86, .202, whiteSteel);
    pole(.86, 1.06, .233, satin);
    pole(1.06, 7.59, .108, whiteSteel);
    pole(5.68, 5.78, .164, alloy);
    pole(7.58, 7.83, .23, whiteSteel);
    pole(7.83, 7.97, .155, satin);
    for (double side : {-1., 1.}) {
        auto x = across * side;
        auto stem = p + up * 7.67 + x * 1.34;
        b.tube(p + up * 7.68, stem, .047, whiteSteel);
        b.tube(p + up * 7.65 + x * .35, stem + up * .21, .031, whiteSteel);
        b.tube(stem - up * .19, stem + up * .27, .051, zinc);
        b.tube(stem - up * .23, stem - up * .081, .191, whiteSteel, 10, true);
        b.tube(stem - up * .445, stem - up * .234, .146, lampLight, 10, true);
        b.box(stem - up * .291, .169, .106, .169, lampLight);
        b.tube(stem - up * .48, stem - up * .446, .131, whiteSteel, 8, true);
    }
}

void shelter(Builder& b, Vec3 p, double side) {
    // Bronze and pale metal roof strips over an open waiting area. The
    // boarding edge is on the track side and varies across the two stops.
    constexpr int bays = 10, facets = 10;
    auto arc = [&](int node, double x, double offset) {
        double a = (double(node) / facets - .5) * 2.3;
        return p + across * x + inland * (std::sin(a) * (1.65 + offset)) +
               up * (1.71 + std::cos(a) * (1.65 + offset));
    };
    constexpr Paint copper{0x907969, steel}, inner{0x8d8375, steel};
    for (int i = 0; i < 2 * bays; i++) {
        double a = 1.68 * (i - bays), c = a + 1.68;
        for (int j = 0; j < facets; j++) {
            b.quad(arc(j, a, 0.), arc(j + 1, a, 0.), arc(j + 1, c, 0.), arc(j, c, 0.),
                   i % 2 ? copper : bronze);
            b.quad(arc(j, a, -.065), arc(j, c, -.065), arc(j + 1, c, -.065), arc(j + 1, a, -.065), inner);
            if (i % 2 == 0 || i + 1 == 2 * bays) {
                double x = i + 1 == 2 * bays ? c : a;
                b.beam(arc(j, x, -.036), arc(j + 1, x, -.036), .061, .113, alloy);
            }
        }
    }
    for (int j : {0, facets})
        b.box(arc(j, 0, -.031), 33.72, .118, .096, bronze);
    for (int i = 0; i <= bays; i++) {
        double x = (i - .5 * bays) * 3.36;
        auto foot = p + across * x + inland * (.94 * side);
        b.tube(foot - up * .42, foot + up * 2.69, .082, dark, 8);
        b.tube(foot - up * .23, foot + up * .24, .128, alloy, 8, true);
        b.beam(foot + up * 2.18, arc(4, x, -.065), .075, .095, bronze);
        b.beam(foot + up * 2.18, arc(6, x, -.065), .075, .095, bronze);
        if (i == bays)
            continue;
        for (double y : {.2, .46, 1.02})
            b.tube(foot + up * y, foot + up * y + across * 3.36, .029, alloy, 6);
        if (i % 3 == 1) {
            auto bench = foot + across * 1.68 - inland * (.36 * side);
            for (int j = 0; j < 5; j++)
                b.box(bench + up * .43 + inland * (.105 * (j - 2)), 2.48, .061, .095, bronze);
            for (int j = 0; j < 3; j++)
                b.box(bench + up * (.59 + .105 * j) + inland * (.229 * side), 2.48, .094, .053, bronze);
            for (double dx : {-.92, .92})
                b.box(bench + across * dx + up * .08, .083, .67, .35, alloy);
            for (double dx : {-1.19, 0., 1.19}) {
                auto arm = bench + across * dx;
                b.tube(arm + up * .44, arm + up * .64, .026, alloy, 6);
                b.tube(arm + up * .64 - inland * .2, arm + up * .64 + inland * .2, .026, alloy, 6);
            }
        }
    }
}

void catenary(Builder& b) {
    // The historic streetcar reservation. Heights include the local grade
    // relative to the Ferry Building ground datum (bay.h16.bin).
    constexpr std::array<Vec3, 6> stations{{{-97., -.12, 45.},
                                            {-58., .01, 44.93},
                                            {-14., -.04, 44.84},
                                            {15., .06, 44.79},
                                            {60., .21, 44.63},
                                            {96., .28, 41.8}}};
    constexpr double backs[]{48.85, 47.91, 48.14, 48.29, 48.15, 45.50};
    // The curbs turn more sharply than the rails. Follow each curb at
    // the ends to keep the bases outside the car and pedestrian paths.
    constexpr double frontRow[]{41.90, 41.18, 41.41, 41.70, 41.97, 39.88};
    constexpr double backRow[]{53.40, 51.59, 51.82, 51.97, 51.83, 50.67};
    auto contact = [&](int i, int side) {
        auto p = stations[i];
        return Vec3{p.x, p.y + 5.71, side ? backs[i] : p.z};
    };
    for (int i = 0; i < int(stations.size()); i++) {
        auto p = stations[i];
        Vec3 north{p.x, p.y, frontRow[i]}, south{p.x, p.y, backRow[i]};
        twinLamp(b, north);
        twinLamp(b, south);
        b.tube(north + up * 6.18, south + up * 6.18, .019, dark, 5);
        for (int side : {0, 1}) {
            auto end = contact(i, side);
            b.tube(end, end + up * .47, .027, dark, 5);
            if (i == 0)
                continue;
            auto start = contact(i - 1, side);
            for (int j = 0; j < 5; j++) {
                auto cord = [&](double t) { return start + (end - start) * t - up * (.384 * t * (1. - t)); };
                b.tube(cord(j * .2), cord((j + 1) * .2), .018, dark, 5);
            }
        }
    }
}
} // namespace

void ferryPlaza(Builder& b) {
    b.start();
    millennium(b, {-24.4, .248, 61.1});
    millennium(b, {33.3, .32, 61.1});
    shelter(b, {-34.55, 0., 41.97}, -1.);
    shelter(b, {37.57, .195, 52.44}, 1.);
    catenary(b);
    // Ground anchors follow the actual arc. Leave both crossing gaps open.
    constexpr Vec3 edge[] = {{-54, -.33, 66.84}, {-48, -.34, 68.19}, {-42, -.35, 69.54}, {-36, -.32, 70.53},
                             {-30, -.24, 71.24}, {-24, -.11, 71.95}, {-18, -.21, 72.66}, {-12, -.23, 72.96},
                             {-6, -.20, 73.0},   {0, -.18, 73.04},   {24, -.27, 71.92},  {30, -.12, 71.24},
                             {36, 0., 70.56},    {42, -.14, 69.67},  {48, -.15, 68.59},  {54, -.14, 67.29},
                             {60, -.07, 65.61}};
    for (auto p : edge)
        bollard(b, p + up * .359);
}
} // namespace frog::architecture
