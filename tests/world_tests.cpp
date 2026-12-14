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
void checkChart() {
    auto p = position(46.5775, 8.005, 3954);
    require(length(fromChart(chart(geographic(p))) - p) < 1.e-7, "local chart round trip");
    for (double lat : {-90., -89.999, 0., 46., 90.})
        for (double lon : {-180., -.01, 0., 123., 179.999, 180.})
            for (double altitude : {-50., 4500., 18000000., maxAltitude}) {
                auto point = position(lat, lon, altitude);
                auto g = geographic(point);
                require(std::abs(g.lat - lat) < 1.e-9 && std::abs(g.alt - altitude) < 1.e-6,
                        "ECEF latitude and altitude");
                require(length(position(g.lat, g.lon, g.alt) - point) < 1.e-6, "ECEF coordinate round trip");
                auto b = tangent(g);
                Vec3 axis{3., 4., -5.};
                require(length(b.local(b.world(axis)) - axis) < 1.e-10, "orthonormal local frame");
            }
    std::vector<uint16_t> heights(resolution * resolution, 500);
    const int c = resolution / 2;
    heights[c * resolution + c] = 1300;
    require(elevation(heights, 0, 0) == 700, "bilinear cell centre");
    require(elevation(heights, extent / resolution / 2, extent / resolution / 2) == 1300, "texel centre");
    require(elevation(heights, extent, -extent) == 500, "sample clamping");
    Camera cam{fromChart({0., 0., 0.})};
    cam.constrain({heights, {}});
    require(geographic(cam.eye).alt > 716 && geographic(cam.eye).alt < 1316, "nearby terrain clearance");
    cam.eye = position(-44., 179.5, 82e6);
    cam.constrain({heights, {}});
    require(std::abs(geographic(cam.eye).alt - maxAltitude) < 1e-6 &&
                std::abs(geographic(cam.eye).lon - 179.5) < 1e-9,
            "flight limits");
}

void checkOrbit() {
    std::vector<uint16_t> h(resolution * resolution, 1000);
    Terrain terrain{h, {}};
    Camera cam{fromChart({420, 4500, -170}), .06, -35 * rad};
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

    require(length(unit(target) - cam.forward()) < 1e-7, "pivot stays centred");
    orbit->scroll(100);
    orbit->apply(cam, terrain, 10.);
    require(geographic(cam.eye).alt >= 1015.999 && orbit->range >= 30, "zoom limits");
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
        cam.eye = fromChart({pos, 16000, -pos});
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

void checkGlobe() {
    for (double alt : {3500., 180000., 16000000.})
        for (double lon : {-179.99, 15., 180.}) {
            Camera cam{position(35., lon, alt), 0., -90 * rad, 44 * rad};
            Globe globe(cam);
            globe.zoom(cam, {}, .20, -.1, 1.5, 5.);
            require(globe.anchor.has_value(), "pick on the visible disc");
            Vec3 point = position(globe.anchor->lat, globe.anchor->lon, globe.anchor->alt);
            for (int i = 0; i < 80; ++i) {
                globe.apply(cam, {}, 1. / 60.);
                require(length(unit(point - cam.eye) - cam.ray(.20, -.1, 1.5)) < .000001,
                        "stationary zoom anchor");
            }
            require(geographic(cam.eye).alt < alt * .5, "zoom changes altitude");
            globe.move(-.15, .15, 1.5);
            globe.apply(cam, {}, .016);
            require(length(unit(point - cam.eye) - cam.ray(-.15, .15, 1.5)) < .000001,
                    "stationary drag anchor");
        }
    auto map = tour(5, 0);
    require(!Orbit::pick(map, {}, .93, .93, 1.5), "space miss");
    require(visiblePatches(frameOf(map, 1080, 720, 0, 15, 1, 0)).empty(), "no microgeometry from space");
    require(length(tour(6, .00001).eye - map.eye) < .01, "descent starts at globe");
    auto finish = tour(6, descentSeconds - .00001);
    auto eiger = tour(1, 0);
    require(length(finish.eye - eiger.eye) < .01 && length(finish.forward() - eiger.forward()) < 1.e-6,
            "continuous final approach");
    auto prev = tour(6, 0);
    for (int i = 1; i <= int(descentSeconds * 60); ++i) {
        auto cam = tour(6, i / 60.);
        require(length(cam.forward() - prev.forward()) < .02, "smooth viewing direction");
        require(length(cam.up() - prev.up()) < .02, "smooth camera roll");
        prev = cam;
    }
    auto milan = geographic(tour(7, traverseSeconds).eye);
    require(milan.lat < 45.5 && milan.lon > 9.2, "flight beyond Alpine coverage");
    std::vector<uint16_t> dem(demWidth * demWidth / 2, 400);
    for (int i = 0; i < demWidth / 2; ++i)
        dem[i * demWidth] = 800;
    require(globalHeight(dem, {0., -180., 0.}) == 600 && globalHeight(dem, {0., 180., 0.}) == 600,
            "wrap seam");
    require(globalHeight(dem, {90., 22., 0.}) == 400 && globalHeight(dem, {-90., 22., 0.}) == 400,
            "pole clamp");
}
void checkMapAnchor() {
    constexpr double aspect = 1.6;
    for (double lat : {-89.999, -30., 45., 90.})
        for (double height : {150., 180000., 15700000.})
            for (double yaw : {0., 89., 231.}) {
                Orbit orbit{position(lat, 179.999, 0.), yaw * rad, -40. * rad, height, height, {}};
                MapAnchor grab;
                Camera camera;
                orbit.applyMap(camera, {}, grab, 0.);
                auto initial = camera;
                grab.grab(camera, {}, .08, .1, aspect);
                require(grab.anchor.has_value(), "oblique pick on visible surface");
                orbit.rebase(camera, *grab.anchor);
                Vec3 p = position(grab.anchor->lat, grab.anchor->lon, grab.anchor->alt);
                orbit.applyMap(camera, {}, grab, 1. / 60.);
                require(length(initial.eye - camera.eye) < .001 &&
                            length(initial.right() - camera.right()) < 1.e-7,
                        "press does not move camera at a pole");
                grab.move(-.067, .15, aspect);
                orbit.goal = .5 * orbit.range;
                for (int i = 0; i < 40; ++i) {
                    orbit.applyMap(camera, {}, grab, 1. / 60.);
                    require(length(unit(p - camera.eye) - camera.ray(-.067, .15, aspect)) < 1.e-7,
                            "tilted drag and zoom preserve anchor across meridians");
                }
            }
    for (double lat : {-90., 90.}) {
        Camera cam{position(lat, 179.99, 1000.), 90. * rad, -90. * rad, 49. * rad};
        Globe globe(cam);
        globe.grab(cam, {}, -.1, -.13, 1.5);
        require(globe.anchor.has_value(), "grab across polar meridians");
        for (int i = 0; i <= 120; ++i) {
            Vec3 right = cam.right();
            double t = i / 120.;
            globe.move(std::lerp(-.1, -.08, t), std::lerp(-.13, .2, t), 1.5);
            globe.apply(cam, {}, 1. / 60.);
            require(length(cam.right() - right) < .001, "no meridian flip during polar drag");
        }
    }
    struct Level : HeightLayer {
        double height = 100.;
        double sample(Geo, double, double) const override { return height; }
    } layer;
    Terrain terrain{};
    terrain.pages = &layer;
    Camera cam;
    MapAnchor pointer;
    Orbit orbit{position(53., 1., 100.), 30 * rad, -30 * rad, 500., 500., {}};
    orbit.applyMap(cam, terrain, pointer, 0.);
    pointer.grab(cam, terrain, .33, .25, aspect);
    require(pointer.anchor.has_value(), "pick before streaming update");
    auto location = *pointer.anchor;
    orbit.rebase(cam, location);
    auto before = geographic(cam.eye).alt;
    layer.height += 200.;
    orbit.applyMap(cam, terrain, pointer, 1. / 60.);
    auto point = position(location.lat, location.lon, layer.height);
    require(std::abs(geographic(cam.eye).alt - before - 200.) < .001 &&
                length(unit(point - cam.eye) - cam.ray(.33, .25, aspect)) < 1.e-7,
            "new elevation moves the camera with the grabbed point");
}
void checkReprojection() {
    auto a = frameOf(tour(0, 34), 1440, 900, 34, 1, 1, 0);
    auto b = frameOf(tour(0, 34.01), 1440, 900, 34.01, 1, 1, 0);
    reproject(b, a, 7);
    require(b.sampleInfo.z > .8f, "history retained at interactive rates");
    auto skip = frameOf(tour(0, 35), 1440, 900, 35, 1, 1, 0);
    reproject(skip, a, 8);
    require(skip.sampleInfo.z == 0, "seek invalidates history");
    auto resize = frameOf(tour(0, 34), 1280, 900, 34, 1, 1, 0);
    reproject(resize, a, 8);
    require(resize.sampleInfo.z == 0, "resize invalidates history");
    double x = 0, y = 0;
    for (unsigned k = 0; k < 8; k++) {
        auto f = a;
        reproject(f, a, k);
        x += f.sampleInfo.x;
        y += f.sampleInfo.y;
    }
    require(x == 0 && y == 0, "unbiased jitter sequence");
    for (unsigned n = 1; n <= 128; ++n) {
        x = y = 0;
        bool used[128]{};
        double resolved = 0;
        for (unsigned i = 0; i < n; ++i) {
            auto f = a;
            f.metering.z = float(n);
            f.cloudHistory.w = 1.f;
            reproject(f, skip, i);
            auto sample = f.sampleInfo;
            x += sample.x;
            y += sample.y;
            auto k = unsigned((sample.y + .5f) * n);
            require(k < n && !used[k] && std::abs(sample.x) < .5f && std::abs(sample.y) < .5f,
                    "each frozen sample occupies a separate pixel stratum");
            used[k] = true;
            require(f.cloudHistory.w == 0 && sample.w == float(i), "independent frozen cloud march");
            resolved = resolved * sample.z + i * (1. - sample.z);
        }
        require(std::abs(x) < 1e-5 && std::abs(y) < 1e-5, "centred exposure at every sample count");
        require(std::abs(resolved - (n - 1.) * .5) < 1e-4, "equal weights throughout a frozen exposure");
    }
}
void checkTours() {
    for (int landmark : {1, 2, 3, 4, 9}) {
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
            dir = tangent(geographic(camera.eye)).local(dir);
            const auto& m = f.viewProj;
            auto depth = [&](double z) {
                return (m[2] * dir.x + m[6] * dir.y + m[10] * dir.z + m[14] / z) /
                       (m[3] * dir.x + m[7] * dir.y + m[11] * dir.z);
            };
            require(std::abs(depth(.5) - 1) < 1e-6 && std::abs(depth(75000000)) < 1e-10,
                    "reversed Z endpoints");
            auto mirror = f.mirrorView;
            require(mirror.x > 0.f && mirror.x < 1.f && mirror.y > 0.f &&
                        std::abs(mirror.y*mirror.w+mirror.z+1.f)<1.e-5f &&
                        (1.f-mirror.z)/mirror.y > 1.15f,"reflection guard band");
            if (f.upTan.y > .001f) {
                float level = f.forwardTime.y / (f.upTan.w*f.upTan.y);
                require(mirror.w <= std::max(level,-1.f),"mirror clipped the horizon");
            }
            require(std::abs(length(sunlight(s / 10.)) - 1) < 1e-10, "solar direction");
        }
    }
}
} // namespace

int main() {
    checkChart();
    checkMesh();
    checkOrbit();
    checkReprojection();
    checkTours();
    checkGlobe();
    checkMapAnchor();
    std::cout << "World checks passed\n";
}
