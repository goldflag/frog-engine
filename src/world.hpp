#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <optional>
#include <vector>

namespace frog {
constexpr double rad = 0.017453292519943295;
constexpr double radius = 6371000;
constexpr double centerLat = 46.55, centerLon = 8;
constexpr float extent = 128000;
constexpr int resolution = 4096;
constexpr int patchSide = 64;
constexpr float detailExtent = 24576;
constexpr int levels = 9;
constexpr float finestStep = extent / resolution / 8;
constexpr float maxRelief = 5000; // conservative elevation bound for the Alps chart
constexpr int maxPatches = 64 + 48 * (levels - 1);
constexpr double flightBound = 48000;

struct Vec3 {
    double x{}, y{}, z{};
    Vec3 operator+(Vec3 b) const { return {x + b.x, y + b.y, z + b.z}; }
    Vec3 operator-(Vec3 b) const { return {x - b.x, y - b.y, z - b.z}; }
    Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
};
double length(Vec3 v);
Vec3 unit(Vec3 v);
Vec3 position(double latitude, double longitude, double elevation);
double latitude(double z);
double longitude(double x);
double elevation(std::span<const uint16_t> heights, double x, double z, double span = extent);

struct Terrain {
    std::span<const uint16_t> heights, detail;
    double surface(double x, double z, double distance = 0) const;
};

struct Camera {
    Vec3 eye;
    double yaw{}, pitch{}; // radians, yaw north to east, positive pitch up
    double fov = 58 * rad;
    Vec3 forward() const;
    Vec3 right() const;
    Vec3 up() const;
    void aim(Vec3 target);
    void constrain(Terrain);
};
// Orbit around a geographic point picked from the current elevation maps.
// x and y are normalized device coordinates, with +y pointing down.
struct Orbit {
    Vec3 focus;
    double yaw, pitch, range, goal;
    static std::optional<Orbit> pick(const Camera&, Terrain, double x, double y, double aspect);
    void drag(double dx, double dy);
    void scroll(double amount);
    void apply(Camera&, Terrain, double dt);
};
Camera tour(int preset, double seconds);
Vec3 sunlight(double hour);

struct alignas(16) Float4 {
    float x, y, z, w;
};
struct Frame {
    std::array<float, 16> viewProj;
    Float4 eye, rightTan, upTan, forwardTime, sun;
    Float4 viewport; // pixel width, height, minimum metres per pixel, near plane
    Float4 world;
};
static_assert(sizeof(Frame) == 176);
Frame frameOf(const Camera&, uint32_t width, uint32_t height, double time, double hour, float exposure,
              int debug);

struct Patch {
    float x, z, step, level;
}; // origin in grid cells relative to the level centre
std::vector<Patch> visiblePatches(const Frame&, bool cull = true);
std::vector<uint16_t> patchIndices();
} // namespace frog
