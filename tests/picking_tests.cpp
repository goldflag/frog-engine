#include "picking.hpp"
#include <iostream>
#include <stdexcept>

namespace {
using namespace frog;
void require(bool ok, const char* why) {
    if (!ok)
        throw std::runtime_error(why);
}
Vec3 earth(Vec3 p) {
    auto g = fromBayChart(p);
    return position(g.lat, g.lon, g.alt);
}

void house(bool gable) {
    District d{};
    d.points = {{-12, -6}, {12, -6}, {12, 6}, {-12, 6}};
    d.triangles = {0, 1, 2, 0, 2, 3};
    constexpr uint64_t key = 0x54ab127833cb007aull;
    d.identities.push_back(key);
    d.buildings.push_back({{0, 36, 0, 22}, {1, 0, 12, 6}, 0, 4, 0, 1, 7, gable ? 1u << 27 : 0u, 4, 5, {}});
    d.groups.push_back({{0, 20, 0, 23}, 0, 1, 0, 0});
    d.table.region[1].buildings = 1;
    CityPicker scene;
    scene.takeBuildings(std::move(d));
    Terrain map{};
    map.objects = &scene;

    auto view = [&](Vec3 eye, Vec3 target) {
        Camera cam;
        cam.eye = earth(eye);
        cam.aim(earth(target));
        return cam;
    };
    auto overhead = view({1, 130, 3}, {1, 0, 3});
    auto roof = Orbit::pick(overhead, map, 0., 0., 1.);
    require(roof && roof->object && roof->object->feature == key, "stable building identity");
    auto h = geographic(roof->focus).alt;
    require(std::abs(h - (gable ? 34.74 : 36.)) < .001, "roof slope");
    auto cam = view({3, 29, 60}, {3, 29, 0});
    auto wall = Orbit::pick(cam, map, 0., 0., 1.);
    require(wall && wall->object && std::abs(wall->range - 54.) < .001, "nearest facade on a grazing ray");
    auto eye = cam.eye;
    wall->apply(cam, map, 0);
    require(length(cam.eye - eye) < .001, "enter orbit without a camera jump");
    wall->drag(40, -12);
    wall->scroll(1.);
    wall->apply(cam, map, .12);
    require(dot(unit(wall->focus - cam.eye), cam.forward()) > 1. - 1e-10, "no ground snap on orbit or zoom");
    Globe globe(overhead);
    globe.grab(overhead, map, 0, 0, 1);
    require(globe.anchor && std::abs(globe.anchor->alt) < .001, "map grab stays on the ground");
    auto under = view({0, 2, 70}, {0, 2, 0});
    require(!scene.intersect(under.eye, under.forward()), "space beneath a raised part remains open");
    auto outside = view({14, 81, 0}, {14, 0, 0});
    auto ground = Orbit::pick(outside, map, 0., 0., 1.);
    require(ground && !ground->object, "a near miss falls back to terrain");
    std::vector<uint16_t> hill(resolution * resolution, 660);
    map.bay = hill;
    auto hidden = Orbit::pick(overhead, map, 0., 0., 1.);
    require(hidden && !hidden->object && std::abs(geographic(hidden->focus).alt - 66.) < .01,
            "terrain occludes objects");
}

void bay() {
    CityPicker scene;
    scene.addLandmarks(landmarks());
    auto hit = [&](double lat, double lon, double height = 510) {
        auto eye = position(lat, lon, height);
        return scene.intersect(eye, unit(eye) * -1.);
    };
    auto tower = hit(37.7898, -122.395333);
    require(tower && tower->name == "181 Fremont" && tower->distance < 300, "Fremont roof");
    auto bridge = hit(37.81975, -122.47855);
    require(bridge && bridge->name == "Golden Gate Bridge" && std::abs(bridge->distance - 430) < 20,
            "bridge deck");
    auto lower = hit(37.81975, -122.47855, 35);
    require(!lower, "water under bridge");
    require(!hit(37.805, -122.464), "unobstructed bay");
    require(!hit(37.7898, -122.395333, 1600000), "no local geometry from space");
}
} // namespace
int main() {
    try {
        house(false);
        house(true);
        bay();
        std::cout << "Facade, roof, landmark, bridge and occlusion queries passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
