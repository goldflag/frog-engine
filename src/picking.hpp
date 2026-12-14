#pragma once
#include "district.hpp"
#include "landmarks.hpp"

namespace frog {
struct Sight;
std::optional<ObjectHit> pickLandmark(const Sight&, Terrain, Vec3 eye, Vec3 ray, float worldSeconds = 0,
                                       std::optional<double> level = {});
struct VectorTile;
std::optional<ObjectHit> pickVectorTile(const VectorTile&, Terrain, Vec3 eye, Vec3 ray);

// A CPU query surface for camera targets. Built only for interactive sessions
// or an explicit orbit. No device readback or waiting on a submitted frame.
class CityPicker final : public ObjectLayer {
    struct Shape {
        Float4 bound;
        uint32_t first, count;
        std::string_view name;
    };
    struct Vertex {
        float x, y, z;
        operator Vec3() const { return {x, y, z}; }
    };
    std::vector<Shape> structures, blocks;
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Building> buildings;
    std::vector<uint64_t> identities;
    std::vector<Point> points;
    std::vector<uint32_t> roofs;

  public:
    void addLandmarks(std::span<const Landmark>);
    void takeBuildings(District&&);
    std::optional<ObjectHit> intersect(Vec3 eye, Vec3 direction) const override;
};
} // namespace frog
