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
    interaction();
    equator();
    navigation();
    places(argc > 1 ? argv[1] : "data");
    std::cout << "Camera interactions passed\n";
}
