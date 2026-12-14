#include "flight.hpp"
#include "places.hpp"
#include "landmarks.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace frog;
namespace {
void require(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}
void advance(Flight& f, int frames, Vec3 keys = {}) {
    for (int i = 0; i < frames; ++i) {
        f.tick(1. / 60., keys, false);
        auto g = geographic(f.cam.eye);
        require(std::isfinite(g.lat + g.lon + g.alt + f.cam.pitch + f.cam.yaw), "finite camera");
        require(g.alt >= 15.999 && g.alt <= maxAltitude + .001, "surface to space range");
    }
}
void groundCamera() {
    struct Level : HeightLayer {
        double ground = 93.;
        double sample(Geo, double, double) const override { return ground; }
    } elevation;
    Terrain terrain{};
    terrain.pages = &elevation;
    Flight f(terrain);
    f.cam.eye = position(48.85, 2.32, 670.);
    f.cam.yaw = 0.;
    f.walk();
    auto start = geographic(f.cam.eye);
    require(!f.globe && f.groundHeight && std::abs(start.alt - 94.7) < .001, "walk at eye level");
    f.cam.pitch = 90 * rad;
    for(int i=0;i<60;i++) f.tick(1./60.,{0,0,1},false);
    auto g = geographic(f.cam.eye);
    auto step = (g.lat-start.lat)*rad*radius;
    require(std::abs(g.alt - start.alt) < .001 && step > 1.3 && step < 1.56, "walk follows heading");
    elevation.ground = 83.5;
    f.followTerrain();
    require(std::abs(geographic(f.cam.eye).alt-85.2)<.001, "late DEM follows camera");
    f.tick(1.,{0,-1,0},true);
    require(*f.groundHeight==.8,"walking lower bound");
    f.walk();
    require(!f.groundHeight && geographic(f.cam.eye).alt>99.49,"return to flight clearance");
    f.walk();
    f.preset(5);
    require(!f.groundHeight && f.globe,"leave walk on preset");
    f.zoom(2.);
    require(std::abs(f.cam.fov-6.*rad)<1.e-9,"long lens zoom bound");
}
void interaction() {
    Flight f({});
    require(f.globe && !f.autoplay, "interactive launch");
    auto start = geographic(f.cam.eye);
    f.click(.18, -.08, 1.6, false);
    f.drag(-30, 50, -.10, .15, 1.6, false);
    advance(f, 1);
    auto g = geographic(f.cam.eye);
    require(std::abs(g.lon - start.lon) > 10. && std::abs(g.lat - start.lat) > 10., "drag pans planet");
    f.click(0., 0., 1.6, true);
    advance(f, 60);
    require(geographic(f.cam.eye).alt < start.alt * .31, "double click brings point closer");
    f.drag(24, 110, 0., 0., 1.6, true);
    advance(f, 5);
    require(f.orbit && !f.globe && f.cam.pitch > -89 * rad, "right drag tilts at orbital range");
    f.scroll(0, 0, 1.6, 45.);
    advance(f, 110);
    require(geographic(f.cam.eye).alt < 4000., "dolly to surface");
    f.overhead();
    f.scroll(0., 0., 1.6, -80.);
    advance(f, 135);
    require(geographic(f.cam.eye).alt > 43000000., "return to space");
    f.preset(6);
    advance(f, 120);
    f.toggleAutoplay();
    auto prev = f.cam.eye;
    advance(f, 5);
    require(length(prev - f.cam.eye) < 1e-6, "pause");
    f.toggleAutoplay();
    advance(f, 10);
    require(length(prev - f.cam.eye) > 5000, "resume");
    f.preset(1);
    f.toggleOrbit();
    require(f.orbit && !f.autoplay, "orbit a mountain");
    advance(f, 5, {0, 0, 1});
    require(!f.orbit && !f.autoplay && !f.globe, "manual control");
    f.preset(7);
    advance(f, 5100);
    require(!f.autoplay && geographic(f.cam.eye).lat < 45.5, "stop in Milan");
    f.setLocalTime(22.);
    require(std::abs(f.localTime() - 22.) < 1.e-7, "local time");
    f.preset(0, 33);
    f.chapter(true);
    require(f.time == 37. && f.worldTime == 37. && f.autoplay, "jump forward");
    f.toggleAutoplay();
    f.chapter(false);
    advance(f, 12);
    require(!f.autoplay && f.paused && f.time == 29 && f.worldTime == 29, "pause and seek");
    advance(f, 60, {0, 0, 1});
    require(!f.paused && std::abs(f.worldTime - 30) < 1.e-8 && f.time == 29, "independent traffic clock");
    f.preset(0, 280.);
    f.chapter(true);
    require(f.time == 0 && f.autoplay, "restart after the orbit");
}
void mapControls() {
    constexpr double aspect = 1.6;
    Flight f({});
    f.cam.eye = position(35., 179.9999, 2000.);
    f.overhead();
    auto target = [&](double x = 0., double y = 0.) {
        auto picked = Orbit::pick(f.cam, {}, x, y, aspect);
        require(picked.has_value(), "visible map target");
        return picked->focus;
    };
    auto origin = target();
    f.mapPan(.13, .08, aspect);
    require(geographic(f.cam.eye).lon < -179. && geographic(f.cam.eye).lat < 35. &&
                length(target(-.26, -.16) - origin) < .001,
            "map arrows travel in screen directions across the date line");
    auto centre = target();
    f.mapZoom(1.);
    advance(f, 90);
    require(std::abs(geographic(f.cam.eye).alt - 1000.) < .001, "map plus doubles the scale");
    f.mapZoom(-1.);
    advance(f, 90);
    require(std::abs(geographic(f.cam.eye).alt - 2000.) < .001, "map minus reverses plus");
    f.toggle3D();
    advance(f, 12);
    require(f.inMap() && std::abs(f.mapTilt() - 25.) < .001, "tilt has a smooth midpoint");
    advance(f, 14);
    require(std::abs(f.mapTilt() - 50.) < .001 && length(target() - centre) < .001, "3D keeps centre");
    f.mapTurn(40., 4.);
    require(std::abs(f.mapTilt() - 54.) < .001 && f.cam.yaw > 39. * rad, "relative map turn");
    f.resetMap(true, false);
    advance(f, 26);
    require(std::abs(f.mapTilt() - 54.) < .001 && std::abs(f.cam.yaw) < 1.e-7 &&
                length(target() - centre) < .001,
            "north reset preserves tilt and centre");
    f.mapTurn(-30., 0.);
    f.resetMap(false, true);
    advance(f, 26);
    require(std::abs(f.mapTilt()) < .001 && std::abs(f.cam.yaw + 30 * rad) < .0001 &&
                length(target() - centre) < .001,
            "top down preserves bearing and centre");
    f.mapTurn(85., 40.);
    auto selected = target(.25, .35);
    f.click(.25, .35, aspect, false);
    f.drag(50., -3., .39, .33, aspect, false);
    advance(f, 1);
    require(length(target(.39, .33) - selected) < .001 && std::abs(f.mapTilt() - 40.) < .001,
            "ordinary drag pans a tilted map");
    f.click(.39, .33, aspect, true);
    advance(f, 115);
    require(length(target() - selected) < .001 && f.orbit && f.orbit->range < 650.,
            "double click centres and approaches the selected point in 3D");
    f.resetMap(true, true);
    advance(f, 26);
    require(f.globe && !f.orbit && std::abs(f.cam.yaw) < 1.e-7 && length(target() - selected) < .001,
            "reset restores north-up map over the same point");
    f.toggle3D();
    advance(f, 26);
    f.toggle3D();
    advance(f, 26);
    require(f.globe && length(target() - selected) < .001, "2D and 3D round trip");
}
void mapTransfer() {
    Flight f({}, 1, 9.);
    auto start = f.cam;
    f.explore();
    advance(f, 1);
    require(f.inMap() && !f.autoplay && length(start.eye - f.cam.eye) < .001 &&
                length(start.forward() - f.cam.forward()) < 1.e-7,
            "take over a guided camera without a jump");
    f.setLocalTime(16.5);
    f.setWeather(Weather::Snow);
    f.mapZoom(2.);
    f.resetMap(true, true);
    advance(f, 7);
    f.stopMap();
    start = f.cam;
    advance(f, 60);
    require(f.inMap() && length(start.eye - f.cam.eye) < .001 &&
                length(start.right() - f.cam.right()) < 1.e-7,
            "stop interrupts map turn and zoom");
    require(f.sky.closest() == Weather::Snow && std::abs(f.localTime() - 16.5) < .01,
            "map controls preserve environment");
    f.toggleOrbit();
    require(f.orbit && !f.inMap(), "explicit object orbit remains separate");
    f.walk();
    f.cam.pitch = 19. * rad;
    f.explore();
    f.mapTurn(18., 32.);
    require(f.cam.pitch > 18. * rad, "sky transfer accepts input without jumping");
    f.tick(.5, {}, false);
    require(f.inMap() && !f.groundHeight && std::abs(f.mapTilt() - 32.) < .001,
            "new map input survives transfer");
    f.preset(5);
    f.mapZoom(1.25, .04, .08, 1.6);
    Flight other = f;
    for (int i = 0; i < 12; ++i)
        f.tick(1. / 30., {}, false);
    for (int i = 0; i < 48; ++i)
        other.tick(1. / 120., {}, false);
    require(length(f.cam.eye - other.cam.eye) < .001, "pointer zoom is frame-rate independent");
    f.mapTurn(17., 50.);
    f.mapZoom(1.25, -.04, .05, 1.6);
    other = f;
    f.tick(.4, {}, false);
    advance(other, 24);
    require(length(f.cam.eye - other.cam.eye) < .001 && length(f.cam.right() - other.cam.right()) < 1.e-7,
            "tilted pointer zoom is frame-rate independent");
}
void mapTerrain() {
    struct Bridge : ObjectLayer {
        std::optional<ObjectHit> intersect(Vec3, Vec3) const override { return ObjectHit{70., 42, "Bridge"}; }
        double ground(Geo, double, double) const override { return 8.; }
    } bridge;
    Terrain terrain{};
    terrain.objects = &bridge;
    Flight f(terrain);
    f.cam = {position(35., -3., 100.), 0., -90. * rad};
    f.overhead();
    f.click(0., 0., 1., false);
    advance(f, 5);
    require(f.globe->anchor && std::abs(f.globe->anchor->alt - 8.) < .001 &&
                std::abs(geographic(f.cam.eye).alt - 100.) < .001,
            "map grabs the corrected riverbed below a bridge");
    f.globe.reset();
    f.click(0., 0., 1., true);
    require(f.orbit && f.orbit->object && f.orbit->object->feature == 42 && !f.inMap(),
            "double click in flight picks an object");
    f.explore();
    f.mapTurn(20., 35.);
    require(f.inMap() && f.orbit && f.orbit->object && std::abs(geographic(f.orbit->focus).alt - 30.) < .001,
            "map takes over a selected object orbit");

    struct Hills : HeightLayer {
        double sample(Geo g, double, double) const override {
            return 1500. + 400. * std::sin(g.lat * 90.) + 150. * std::cos(g.lon * 240.) +
                   75. * std::sin(g.lat * 680.);
        }
    } hills;
    f.terrain.objects = nullptr;
    f.terrain.pages = &hills;
    Geo g{.034, 179.995, 0.};
    f.cam = {position(g.lat, g.lon, f.terrain.surface(g) + 25.), 0., -90. * rad, 40. * rad};
    f.overhead();
    f.mapTurn(45., 50.);
    auto selected = Orbit::pick(f.cam, f.terrain, -.25, .25, 1.5);
    require(selected.has_value(), "slope in view");
    f.mapZoom(1., -.25, .25, 1.5);
    for (int i = 0; i < 90; ++i) {
        advance(f, 1);
        Geo eye = geographic(f.cam.eye);
        require(eye.alt >= f.terrain.surface(eye) + 15.999 &&
                    length(unit(selected->focus - f.cam.eye) - f.cam.ray(-.25, .25, 1.5)) < 1.e-6,
                "steep slopes preserve anchor and clearance during approach");
    }
    auto before = f.cam.eye;
    advance(f, 60);
    require(length(before - f.cam.eye) < .001, "clearance on slopes does not cause camera drift");
}
void navigation() {
    Flight f({});
    f.cam = {position(15, 179.95, 1400), 270 * rad, -28 * rad};
    double t = f.hour;
    f.flyTo({15, -179.95, 24000}, false);
    require(f.journey && f.journey->angle < .002, "short arc across date line");
    require(f.tileCamera().eye.x < 0, "start covered");
    advance(f, 90);
    require(geographic(f.tileCamera().eye).lon < -179, "prefetch across date line");
    advance(f, 150);
    auto end = geographic(f.cam.eye);
    require(f.globe && !f.journey && std::abs(end.lon + 179.95) < 1.e-6 && std::abs(f.hour - t) < .001,
            "reach destination with sun unchanged");
    f.flyTo({-15, .05, 15000});
    double top = 0.;
    for (int i = 0; i < 600; ++i) {
        advance(f, 1);
        top = std::max(top, geographic(f.cam.eye).alt);
    }
    require(top > 15000000. && !f.journey && length(f.cam.eye - position(-15, .05, 15000)) < 1.e-5,
            "antipodal route");
    require(std::abs(f.localTime() - 14.5) < .001, "destination daylight");
    f.flyTo({-15, .05, 15000});
    advance(f, 100);
    require(!f.journey && f.globe && length(f.cam.eye - position(-15, .05, 15000)) < 1.e-5,
            "stationary trip");
    f.flyTo({85, 0, 21000});
    advance(f, 5);
    f.scroll(0, 0, 1.6, 1.);
    require(!f.journey && f.globe, "manual zoom interrupts flight");
    f.flyTo({-26, 140, 24000});
    for (int i = 0; i < 600 && f.journey; i++) {
        advance(f, 1);
        f.limitArrival(1564000);
    }
    require(f.globe && std::abs(geographic(f.cam.eye).alt - 1564000) < .001, "offline arrival scale");
}

void places(const std::filesystem::path& data) {
    Places index(data);
    index.edit("");
    require(index.results().size() == 5, "featured destinations");
    index.step(-1);
    require(index.index() == 4, "wrap choices");
    index.edit("fuJ");
    index.append("i");
    require(index.current() && index.current()->name == "Mount Fuji", "partial case insensitive name");
    index.erase();
    require(index.text() == "fuJ", "delete search text");
    for (auto& pin : landmarkPins()) {
        index.edit(pin.name);
        require(index.current() && index.current()->name == pin.name &&
                    index.current()->target.alt == pin.target.alt,
                "landmark search and model name");
    }
    for(auto name: {"Nāpali Coast","Na Pali","Kauaʻi","Exuma","Whitsundays","Thames Estuary"}) {
        index.edit(name);
        require(index.current() && index.current()->target.alt>0.,"coastal chart destinations");
    }
    index.edit(" -34.2, +179.9");
    require(index.current() && std::abs(index.current()->target.lat + 34.2) < .001, "decimal coordinates");
    index.edit("90 -180");
    require(index.current() && index.current()->target.lon == -180, "whitespace and poles");
    for (auto s : {"91, 23", "-12 181", "-20,-12,", "1,2.3x", "--2,2", "12-23", "13,NaN"}) {
        index.edit(s);
        require(!index.current(), "invalid query");
    }
    if (std::filesystem::exists(data / "places.tsv")) {
        index.edit("LonDon");
        require(index.current() && index.current()->region == "United Kingdom", "largest city first");
        index.edit("london,canada");
        require(index.current() && index.current()->region == "Canada", "disambiguate country");
        index.edit("SÃO PAULO");
        require(index.current() && index.current()->region == "Brazil", "accented paste");
    }
}
void equator() {
    Flight f({});
    f.globe.reset();
    f.cam = {position(0, 179.95, 2300), 90 * rad, 0};
    f.speed = 1800;
    advance(f, 720, {0, 0, 1});
    auto g = geographic(f.cam.eye);
    require(g.lon < -179. && g.lon > -179.95 && std::abs(g.lat) < .001, "flight across date line");
    require(std::abs(g.alt - 2300) < 2., "level flight follows curvature");
}
} // namespace
int main(int argc, char** argv) {
    groundCamera();
    interaction();
    mapControls();
    mapTransfer();
    mapTerrain();
    equator();
    navigation();
    places(argc > 1 ? argv[1] : "data");
    std::cout << "Camera interactions passed\n";
}
