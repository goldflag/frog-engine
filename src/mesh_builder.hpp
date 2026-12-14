#pragma once
#include "landmarks.hpp"

namespace frog::architecture {
inline constexpr double pi = 180 * rad;
inline constexpr Vec3 up{0, 1, 0};
enum Finish : uint32_t {
    matte,
    glass,
    steel,
    asphalt,
    facade,
    lamp,
    beacon,
    office = 8,
    litOffice,
    clockHand = 33,
    fabric = 34,
    ashlar = 35,
    displayBoard = 36,
    lagoon = 37,
    weathered = 38,
    creeper = 39,
    tilework = 40,
    fallingWater = 41,
    clapboard = 42,
    shingles = 43,
    sash = 44,
    apron = 45,
    porcelain = 46,
    aircraftPaint = 47,
    cabinWindows = 48,
    terminalGlass = 49,
    terminalRoof = 50,
    standPaving = 51,
    serviceWall = 52,
    parkingDeck = 53
};
struct Paint {
    uint32_t rgb;
    Finish finish = matte;
};
inline constexpr Paint vermilion{0xc7432c, steel}, rust{0x952e21, steel}, scarlet{0xe35a39, steel},
    zinc{0xb7bfc1, steel}, iron{0x6f7c86, steel}, whiteSteel{0xe0e1da, steel}, pier{0xa59b8b},
    pierEdge{0xcac0ad}, road{0x565659, asphalt}, lampLight{0xffdaa4, lamp}, redLight{0xff2713, beacon};

inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline Vec3 ring(double angle, double r = 1) {
    return {r * std::cos(angle), 0, -r * std::sin(angle)};
}

// Build in a feature's local frame and transform to chart coordinates once, at emission.
// The local +z axis runs along the length of a crossing. The upper rim of every loft
// winds counterclockwise looking down, so all solids also work with back-face culling.
struct Builder {
    std::vector<Landmark> meshes;
    std::span<const uint16_t> bayGround{};
    std::string_view name;
    Vec3 origin{}, xAxis{1, 0, 0}, zAxis{0, 0, 1};

    void orient(Vec3 p, Vec3 along) {
        origin = p;
        zAxis = unit({along.x, 0, along.z});
        xAxis = {zAxis.z, 0, -zAxis.x};
    }
    void start() { meshes.emplace_back().name = name; }
    void building(Geo at, double angle = 0) {
        orient(bayChart(at), {-std::sin(angle * rad), 0, std::cos(angle * rad)});
        start();
    }
    Vec3 rotate(Vec3 a) const { return xAxis * a.x + up * a.y + zAxis * a.z; }
    void vertex(Vec3 p, Vec3 n, double u, double v, Paint paint) {
        p = origin + rotate(p);
        n = rotate(n);
        meshes.back().vertices.push_back({float(p.x), float(p.y), float(p.z), float(n.x), float(n.y),
                                          float(n.z), float(u), float(v), paint.rgb, paint.finish});
    }
    void triangle(Vec3 a, Vec3 b, Vec3 c, Paint paint) {
        auto n = unit(cross(b - a, c - a));
        auto& mesh = meshes.back();
        uint32_t k = uint32_t(mesh.vertices.size());
        vertex(a, n, 0, 0, paint);
        vertex(b, n, length(b - a), 0, paint);
        vertex(c, n, .5 * length(b - a), length(c - a), paint);
        mesh.indices.insert(mesh.indices.end(), {k, k + 1, k + 2});
    }
    void quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Paint paint) {
        const Vec3 n = unit(cross(b - a, d - a));
        const double w = length(b - a), h = length(d - a);
        auto& mesh = meshes.back();
        auto base = uint32_t(mesh.vertices.size());
        // Architectural panes carry unit UVs. The integer part of U selects
        // a reproducible room from the pane's local bottom corner.
        bool pane = paint.finish == office || paint.finish == litOffice || paint.finish == sash;
        double u = pane ? double(uint32_t(std::abs(a.x * 67.35 + a.y * 435.57 + a.z * 13.73)) % 4096) : 0.;
        // Repeated sash units may share the same local coordinates on
        // different lots. Pick a different room in each building.
        if (paint.finish == sash)
            u = double((uint32_t(u) + uint32_t(std::abs(origin.x * 23. + origin.z * 421.))) % 4096);
        double right = u + (pane ? 1. : w), top = pane ? 1. : h;
        vertex(a, n, u, 0, paint);
        vertex(b, n, right, 0, paint);
        vertex(c, n, right, top, paint);
        vertex(d, n, u, top, paint);
        mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
    // Rectangle centred at p with half axes u, v.
    void panel(Vec3 p, Vec3 u, Vec3 v, Paint paint) {
        quad(p - u - v, p + u - v, p + u + v, p - u + v, paint);
    }
    void taper(Vec3 a, Vec3 b, double width, double depth, double topWidth, double topDepth, Paint paint) {
        Vec3 u{width / 2, 0, 0}, v{0, 0, depth / 2}, s{topWidth / 2, 0, 0}, t{0, 0, topDepth / 2};
        quad(a - u - v, a - u + v, b - s + t, b - s - t, paint);
        quad(a - u + v, a + u + v, b + s + t, b - s + t, paint);
        quad(a + u + v, a + u - v, b + s - t, b + s + t, paint);
        quad(a + u - v, a - u - v, b - s - t, b + s - t, paint);
        panel(b, t, s, paint);
        panel(a, u, v, paint);
    }
    void box(Vec3 p, double w, double h, double d, Paint paint) {
        if (paint.finish == lamp || paint.finish == beacon)
            meshes.back().lights.push_back({origin + rotate(p), paint.finish == beacon});
        taper(p - up * (h / 2), p + up * (h / 2), w, d, w, d, paint);
    }
    // A square-ended beam. Width runs horizontally across its axis, height normal to that.
    void beam(Vec3 a, Vec3 b, double width, double height, Paint paint) {
        const Vec3 axis = unit(b - a);
        const Vec3 right = std::abs(axis.y) > .99999 ? Vec3{1, 0, 0} : unit(cross(up, axis));
        const Vec3 u = right * (width * .5), v = unit(cross(axis, right)) * (height * .5);
        quad(a - u - v, a + u - v, b + u - v, b - u - v, paint);
        quad(a + u - v, a + u + v, b + u + v, b + u - v, paint);
        quad(a + u + v, a - u + v, b - u + v, b + u + v, paint);
        quad(a - u + v, a - u - v, b - u - v, b - u + v, paint);
        panel(a, v, u, paint);
        panel(b, u, v, paint);
    }
    // Ring strip, including a shared pair at the seam. Used for cables, columns and dials.
    void tube(Vec3 a, Vec3 b, double radius, Paint paint, int sides = 8, bool caps = false) {
        auto& mesh = meshes.back();
        auto base = uint32_t(mesh.vertices.size());
        Vec3 axis = unit(b - a), u = unit(cross(std::abs(axis.y) > .99 ? Vec3{1, 0, 0} : up, axis)),
             v = cross(axis, u);
        const double dist = length(b - a);
        for (int i = 0; i <= sides; ++i) {
            double angle = 2 * pi * i / sides;
            Vec3 n = u * std::cos(angle) + v * std::sin(angle);
            vertex(a + n * radius, n, angle * radius, 0, paint);
            vertex(b + n * radius, n, angle * radius, dist, paint);
            if (i == 0)
                continue;
            uint32_t j = base + 2 * (i - 1);
            mesh.indices.insert(mesh.indices.end(), {j, j + 2, j + 3, j, j + 3, j + 1});
        }
        if (!caps)
            return;
        for (int end = 0; end < 2; end++) {
            auto k = uint32_t(mesh.vertices.size());
            for (int i = 0; i < sides; ++i) {
                double angle = (end ? 2 : -2) * pi * i / sides;
                auto offset = (u * std::cos(angle) + v * std::sin(angle)) * radius;
                vertex((end ? b : a) + offset, end ? axis : axis * (-1), radius * std::cos(angle),
                       radius * std::sin(angle), paint);
                if (i >= 2)
                    mesh.indices.insert(mesh.indices.end(), {k, k + i - 1, k + i});
            }
        }
    }
};
} // namespace frog::architecture
