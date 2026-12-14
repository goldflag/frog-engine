#include "map_labels.hpp"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace frog;
namespace {
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
constexpr float width = 1440, height = 900;
void require(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}

Camera overhead(double lat, double lon, double altitude) {
    return {position(lat, lon, altitude), 0., -90. * rad, 44. * rad};
}

void check(std::span<const MapLabel> labels, const Camera& cam, double elevation = 0.) {
    for (size_t i = 0; i < labels.size(); ++i) {
        const auto& pin = labels[i];
        require(pin.x > 0 && pin.x < width && pin.y > 0 && pin.y < height, "finite in-frame anchor");
        const auto at = pin.place->target;
        const auto target = position(at.lat, at.lon, elevation);
        require(dot(cam.eye - target, target) > 0., "visible hemisphere");
        const auto ray = cam.ray(2. * pin.x / width - 1., 2. * pin.y / height - 1., width / height);
        require(length(ray - unit(target - cam.eye)) < 1.e-6, "anchor projects back to terrain");
        for (size_t j = 0; j < i; ++j) {
            require(std::hypot(pin.x - labels[j].x, pin.y - labels[j].y) > 90., "anchor separation");
            require(pin.place->name != labels[j].place->name, "unique names");
        }
    }
}

void geometry() {
    // Deliberately put a duplicate name far enough away to survive spacing,
    // a smaller neighbour in the same spot and an antipode under the centre.
    auto path = fs::temp_directory_path() /
                ("frog-labels-" + std::to_string(Clock::now().time_since_epoch().count()));
    require(fs::create_directory(path), "create fixture");
    {
        std::ofstream data(path / "places.tsv");
        data << "0\t179.5\tEast\tA\n0\t-179.5\tWest\tB\n0\t179.51\tVillage\tA\n0\t-179.99\tEast\tC\n"
             << "0\t0\tCentre\tD\n89.7\t-166\tNorth\tE\n-89.7\t125\tSouth\tF\n";
    }
    Places places(path);
    MapLabels labels;
    const auto dateLine = overhead(0, 180, 220000);
    auto pins = labels.project(places, dateLine, {}, width, height);
    fs::remove(path / "places.tsv");
    fs::remove(path);
    check(pins, dateLine);
    require(pins.size() == 2 && pins[0].place->name == "East" && pins[1].place->name == "West" &&
                pins[0].x < width / 2 && pins[1].x > width / 2,
            "wrap longitude and keep population order");
    const Place* first = pins[0].place;
    places.edit("East");
    places.step(1);
    auto choice = places.current();
    pins = labels.project(places, dateLine, {}, width, height);
    require(!pins.empty() && pins[0].place == first && places.current() == choice && places.index() == 1 &&
                choice && choice->region == "C",
            "map and search keep independent selection and storage");
    require(labels.project(places, dateLine, {}, width, 0).empty(), "minimized view");
    for (double pole : {-90., 90.}) {
        auto cam = overhead(pole, 57., 220000);
        cam.yaw = 33. * rad;
        pins = labels.project(places, cam, {}, width, height);
        require(pins.size() == 1 && pins[0].place->name == (pole > 0 ? "North" : "South"), "pole");
        check(pins, cam);
        cam.pitch = 45. * rad;
        require(labels.project(places, cam, {}, width, height).empty(), "sky has no labels");
    }
    struct Mountain : HeightLayer {
        bool ridge{};
        double sample(Geo at, double, double) const override {
            return ridge && std::abs(at.lat + .03) < .008 ? 1800. : 350.;
        }
    } mountain;
    Terrain terrain{};
    terrain.pages = &mountain;
    Camera cam{position(-.06, 0., 2000.)};
    cam.aim(position(0., 0., 350.));
    pins = labels.project(places, cam, terrain, width, height);
    require(pins.size() == 1 && pins[0].place->name == "Centre" && !pins[0].landmark &&
                std::abs(pins[0].y - height / 2) < .01,
            "oblique terrain anchor");
    check(pins, cam, 350.);
    mountain.ridge = true;
    require(labels.project(places, cam, terrain, width, height).empty(), "ridge hides a city behind it");
}

void scenes(const fs::path& data) {
    Places places(data);
    MapLabels labels;
    auto sample = [&](std::string_view name, Camera camera, size_t low, size_t high) {
        const auto pins = labels.project(places, camera, {}, width, height);
        check(pins, camera);
        require(pins.size() >= low && pins.size() <= high, "scene density");
        std::cout << name << " (" << pins.size() << ")";
        for (const auto& pin : pins)
            std::cout << "  " << pin.place->name;
        constexpr int frames = 128;
        const auto start = Clock::now();
        for (int i = 0; i < frames; ++i) {
            camera.yaw += .0001;
            (void)labels.project(places, camera, {}, width, height);
        }
        std::cout << "  " << std::chrono::duration<double, std::micro>(Clock::now() - start).count() / frames
                  << " us/frame\n";
    };
    if (fs::exists(data / "places.tsv")) {
        const auto globe = tour(5, 0.);
        sample("Globe", globe, 7, 12);
        auto pins = labels.project(places, globe, {}, width, height);
        require(std::none_of(pins.begin(), pins.end(), [](const auto& pin) { return pin.landmark; }),
                "globe shows cities only");
        sample("Europe", overhead(49., 2., 2.3e6), 9, 16);
        sample("California", overhead(37.79, -122.43, 180000.), 3, 14);
        sample("San Francisco", overhead(37.79, -122.43, 13000.), 3, 8);
        sample("Paris", overhead(48.859, 2.328, 5200.), 3, 8);
    }
    const auto bridge = overhead(37.8199, -122.4783, 3300.);
    sample("Crossing", bridge, 1, 3);
    const auto pins = labels.project(places, bridge, {}, width, height);
    require(!pins.empty() && pins[0].landmark && pins[0].place->name == "Golden Gate Bridge",
            "built-in landmark");
}
} // namespace
int main(int argc, char** argv) {
    geometry();
    scenes(argc > 1 ? argv[1] : "data");
}
