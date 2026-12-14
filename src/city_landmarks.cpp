#include "city_landmarks.hpp"
#include "central_park.hpp"
#include "airside.hpp"
#include "tokyo.hpp"
#include "paris.hpp"
#include <algorithm>
#include <stdexcept>

namespace frog {
std::span<const Sight> cityLandmarks() {
    static const auto all = [] {
        std::vector<Sight> entries;
        for (auto region : {manhattanLandmarks(), europeanLandmarks(), pacificLandmarks(), riverCrossings(), tokyoLandmarks(), parisLandmarks(),
                            centralParkLandmarks(), airside::landmarks()})
            entries.insert(entries.end(), region.begin(), region.end());
        if (entries.size() > maxSights)
            throw std::logic_error("Landmark table full");
        return entries;
    }();
    return all;
}
Landmark makeLandmark(const Sight& site) {
    architecture::Builder b;
    double a = site.angle * rad;
    b.orient({}, {-std::sin(a), 0, std::cos(a)});
    b.name = site.name;
    b.start();
    site.build(b);
    if (b.meshes.size() != 1 || b.meshes.front().indices.empty())
        throw std::logic_error("Expected one landmark mesh");
    return std::move(b.meshes.front());
}
} // namespace frog
