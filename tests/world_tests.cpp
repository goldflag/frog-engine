#include "world.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace frog;

namespace {
void require(bool ok, const char* name) {
    if (!ok)
        throw std::runtime_error(name);
}
double dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

void checkChart() {
    auto p = position(46.5775, 8.005, 3954);
    require(std::abs(latitude(p.z) - 46.5775) < 1e-10 && std::abs(longitude(p.x) - 8.005) < 1e-10,
            "coordinate round trip");
    require(p.x > 0 && p.z < 0, "east and north");
    std::vector<uint16_t> heights(resolution * resolution, 500);
    const int c = resolution / 2;
    heights[c * resolution + c] = 1300;
    require(elevation(heights, 0, 0) == 700, "bilinear cell centre");
    require(elevation(heights, extent / resolution / 2, extent / resolution / 2) == 1300, "texel centre");
    require(elevation(heights, extent, -extent) == 500, "sample clamping");
    Camera cam{};
    cam.constrain({heights, {}});
    require(cam.eye.y > 716 && cam.eye.y < 1316, "nearby terrain clearance");
    cam.eye = {-1e6, 1e6, 1e6};
    cam.constrain({heights, {}});
    require(cam.eye.x == -flightBound && cam.eye.y == 36000 && cam.eye.z == flightBound, "flight limits");
}

void checkOrbit() {
    std::vector<uint16_t> h(resolution * resolution, 1000);
    Terrain terrain{h, {}};
    Camera cam{{420, 4500, -170}, .06, -35 * rad};
    auto initial = cam;
    auto orbit = Orbit::pick(cam, terrain, 0, 0, 1.6);
    require(orbit.has_value(), "centre ray hits terrain");
    orbit->apply(cam, terrain, 0.);
    require(length(cam.eye - initial.eye) < .001, "no jump on orbit entry");
    require(length(cam.forward() - initial.forward()) < 1e-7, "no rotation on orbit entry");
    orbit->drag(220, -40);
    orbit->scroll(4);
    orbit->apply(cam, terrain, .15);
    require(orbit->range < 5000 && orbit->range > orbit->goal, "smooth dolly");
    auto target = orbit->focus - cam.eye;
    target.y -= (target.x * target.x + target.z * target.z) / (2 * radius);
    require(length(unit(target) - cam.forward()) < 1e-7, "pivot stays centred");
    orbit->scroll(100);
    orbit->apply(cam, terrain, 10.);
    require(cam.eye.y >= 1016 && orbit->range >= 30, "zoom limits");
    auto right = Orbit::pick(initial, terrain, .5, .6, 1.6);
    require(right && dot(right->focus - initial.eye, initial.right()) > 0, "off-axis screen ray");
    cam.pitch = 45 * rad;
    require(!Orbit::pick(cam, terrain, 0, 0, 1.6), "sky ray misses terrain");
}

void checkMesh() {
    auto indices = patchIndices();
    require(indices.size() == 6 * patchSide * patchSide, "patch index count");
    for (auto i : indices)
        require(i < (patchSide + 1) * (patchSide + 1), "index bounds");

    // Verify both sides of each altitude threshold. The collapsed child
    // touches the exact lattice of the adjacent parent, across zero as well.
    Camera cam{};
    for (double pos : {-22222.125, -1., 0., 302.125, 43999.25}) {
        cam.eye = {pos, 16000, -pos};
        auto f = frameOf(cam, 1440, 900, 0, 12, 1, 0);
        for (int k = 0; k < levels - 1; ++k) {
            const double step = finestStep * (1 << k);
            f.viewport.z = float(step * .999);
            auto patches = visiblePatches(f, false);
            require(patches.front().level == k && patches.size() == size_t(maxPatches - 48 * k),
                    "complete rings");
            for (int sign : {-1, 1}) {
                auto fine = std::floor((std::floor(pos / step) + sign * 4 * patchSide) * .5) * 2 * step;
                auto coarse = (std::floor(pos / (step * 2)) + sign * 2 * patchSide) * step * 2;
                require(fine == coarse, "shared edge alignment");
            }
            f.viewport.z = float(step);
            patches = visiblePatches(f, false);
            require(patches.front().level == k + 1 && patches.size() == size_t(maxPatches - 48 * (k + 1)),
                    "collapsed ring");
        }
    }
}

void checkTours() {
    for (int landmark = 1; landmark <= 4; ++landmark) {
        require(length(tour(landmark, 0).eye - tour(landmark, 180).eye) < 1e-8, "continuous loop");
        for (int s = 0; s < 180; s += 3) {
            auto camera = tour(landmark, s);
            auto f = frameOf(camera, 1440, 900, s, 12, 1, 0);
            auto visible = visiblePatches(f);
            require(!visible.empty() && visible.size() <= maxPatches, "visible patch count");
            require(visible.size() < visiblePatches(f, false).size(), "culling saves work");
            auto dir = camera.forward();
            require(std::abs(length(dir) - 1) < 1e-10 && std::abs(dot(dir, camera.up())) < 1e-10 &&
                        std::abs(dot(dir, camera.right())) < 1e-10,
                    "orthogonal view axes");
            const auto& m = f.viewProj;
            auto depth = [&](double z) {
                return (m[2] * dir.x + m[6] * dir.y + m[10] * dir.z + m[14] / z) /
                       (m[3] * dir.x + m[7] * dir.y + m[11] * dir.z);
            };
            require(std::abs(depth(.5) - 1) < 1e-6 && std::abs(depth(450000)) < 1e-10,
                    "reversed Z endpoints");
            require(std::abs(length(sunlight(s / 10.)) - 1) < 1e-10, "solar direction");
        }
    }
}
} // namespace

int main() {
    checkChart();
    checkMesh();
    checkOrbit();
    checkTours();
    std::cout << "World checks passed\n";
}
