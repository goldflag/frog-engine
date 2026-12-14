#pragma once

#include "world.hpp"
#include <cstdint>
#include <vector>

namespace frog {
// Local Bay chart metres, y above sea level. Winding and normals face outwards.
// Color is 0x00RRGGBB in sRGB. The material numbers are shared with the renderer.
struct LandmarkVertex {
    float x, y, z, nx, ny, nz, u, v;
    uint32_t color, material;
};
// Corners of an upper roadway surface, ordered around its edge. Forward is
// a to d, with b to c on the driver's right. Direction +1 follows that axis,
// -1 reverses it and 0 splits the carriageway at its centre divider.
struct DeckPanel {
    Vec3 a, b, c, d;
    int lanes, direction;
};
struct Fixture {
    Vec3 point;
    bool red;
    bool wheel{}; // orbiting rim lamp, in the unrotated London Eye mesh
    float strip{}; // vertical light run above point in metres, or zero for one lamp
};
struct Landmark {
    std::vector<LandmarkVertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<DeckPanel> panels;
    std::vector<Fixture> lights;
    std::string_view name;
    // Decorative trim only. Zero keeps a complete silhouette at any distance.
    float maxPixelMetres{};
};

// Each mesh is a spatially compact unit of visibility. Indices start at zero per mesh.
struct Plant {
    Vec3 center;
    double height;
    uint32_t seed;
};
struct LandmarkPin {
    std::string_view name;
    Geo target;
};
std::vector<LandmarkPin> landmarkPins();
std::vector<Plant> rooftopGarden();
std::vector<Landmark> landmarks(std::span<const uint16_t> bayGround = {});
bool replacesFootprint(float x, float z, float height);
} // namespace frog
