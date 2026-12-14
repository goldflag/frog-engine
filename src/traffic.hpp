#pragma once

#include "landmarks.hpp"
#include "world.hpp"

namespace frog {
struct Vehicle {
    float x, y, z;    // contact point, in Bay chart metres
    float yaw, pitch; // radians, clockwise from north and positive nose up
    uint32_t color, model;
    float roll{}; // radians around local +Z, positive when right wheels are higher
};

// Models face local -Z with tyres at y = 0. The white panels tagged by
// bit 24 take their paint colour from the instance.
std::vector<Landmark> vehicles();

class Traffic {
  public:
    explicit Traffic(const std::vector<Landmark>&);
    void sample(double seconds, Terrain, std::vector<Vehicle>& out) const;

  private:
    struct Station {
        Vec3 point;
        double distance, time{}, speed{};
    };
    struct Lane {
        std::vector<Station> road;
        double spacing, speed;
        uint32_t seed;
        Vec3 at(double distance) const;
    };
    std::vector<Lane> lanes;
    Lane downtown{};
};
} // namespace frog
