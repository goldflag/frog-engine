#include "explorer.hpp"
#include "hud.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace frog;

namespace {
void check(bool test, const char* reason) {
    if (!test)
        throw std::runtime_error(reason);
}

void lookup(Places& p) {
    p.edit("San xxxxxxx");
    p.move(4);
    p.move(11, true);
    check(p.selection() == "xxxxxxx", "selection");
    p.append("Francisco");
    check(p.text() == "San Francisco" && p.selection().empty(), "replace selection");
    p.move(3);
    p.erase(true);
    check(p.text() == "SanFrancisco" && p.cursor() == 3, "delete forward");
    p.append(" ");
    p.move(1000);
    p.move(-1000, true);
    check(p.selection() == "San Francisco", "select backwards");
    p.append(std::string(80, 'a'));
    check(p.text().size() == 64 && p.cursor() == 64, "text limit");
    p.move(0);
    p.erase();
    check(p.cursor() == 0 && p.text().size() == 64, "backspace at start");
    p.edit("");
}

void environment(Explorer& ui) {
    Flight f({});
    Environment& env = ui.env;
    env.date = calendarDate("2024-02-29");
    env.setDate(env.dateFraction());
    check(env.dateName() == "Feb 29, 2024", "leap year");
    env.setDate(0.);
    check(env.dateName() == "Jan 1, 2024" && env.sunrise(89) == 12. && env.sunrise(-89) == 0.,
          "polar night and midnight sun");
    env.setDate(1.);
    check(env.dateName() == "Dec 31, 2024", "end of year");
    env.date.reset();
    check(std::abs(env.sunrise(0.) - 6.) < .001 && env.sunrise(51.5) < 5., "June sunrise");
    Place target{"Test", "", {19., 152., 2500.}};
    env.setTime(f, 19.75);
    ui.go(f, target, false);
    f.tick(.4, {}, false);
    check(std::abs(f.localTime() - 19.75) < .001, "custom hour held during flight");
    env.setTime(f, 8.5);
    f.tick(10., {}, false);
    check(!f.journey && std::abs(f.localTime() - 8.5) < .001, "scrub during travel");
    double hour = f.hour;
    ui.go(f, {"Point", "", {0, -99, 8200}}, true);
    f.tick(10., {}, false);
    check(std::abs(f.hour - hour) < .001, "keep sun fixed on Earth");
    env.setTime(f, 23.95);
    env.play(f);
    f.tick(.3, {}, false);
    check(f.cycle && std::abs(f.localTime() - .055) < .001, "day cycle wraps at midnight");
    ui.go(f, target, false);
    f.tick(1., {}, false);
    f.tick(1., {}, false);
    check(std::abs(f.localTime() - .755) < .001, "time advances during travel");
    env.scrub(f, {Action::Clock, {0, 0, 256, 32}}, 255.f);
    check(!f.cycle && std::abs(f.localTime() - (24. - 1. / 60.)) < .001, "last minute on the clock");
    env.selectWeather(f, int(Weather::Storm));
    env.selectWeather(f, int(Weather::Count));
    check(f.observations && f.clouds, "observations enabled");
    env.selectWeather(f, int(Weather::Rain));
    check(!f.observations && f.sky.to == Weather::Rain, "manual weather releases reports");
    f.tick(3., {}, false);
    Frame u{};
    f.sky.apply(u, f.worldTime);
    auto sample = [&](float time) {
        auto frame = u;
        frame.wind.w = time;
        env.apply(frame);
        return Vec3{frame.wind.x * time + frame.advection.x, 0, frame.wind.y * time + frame.advection.y};
    };
    auto p = sample(500);
    env.setWind(Wind::from(90., 12.));
    auto before = sample(500);
    check(length(p - before) < .01, "taking control of wind preserves cloud phase");
    auto after = sample(501);
    check(length(after - before - Vec3{-12., 0., 0.}) < .01, "wind from east");
    env.setWind(Wind::from(270, 13));
    check(length(sample(501) - after) < .01, "changing manual wind keeps the sky in place");
    env.customWind = false;
    check(length(sample(501) - after) < .01 && length(sample(501) - after) < .01,
          "persistent return to preset wind");
    env.lightning = false;
    env.cover = .05;
    env.fog = .07;
    applyWeather(u, Weather::Storm, 505);
    env.apply(u);
    check(u.weather.x == .05f && u.weather.w == .07f && u.advection.w == 0 && u.metering.w < 0.,
          "air overrides");
}

void layout(Explorer& ui) {
    Flight f({});
    unsigned cases = 0;
    size_t maxVertices = 0;
    for (auto [w, h, density] : {std::array{640, 440, 1},
                                 {720, 900, 1},
                                 {800, 500, 1},
                                 {1280, 880, 2},
                                 {1920, 1080, 1},
                                 {2880, 1800, 2},
                                 {1920, 2400, 2},
                                 {3840, 1080, 1}}) {
        ui.density = float(density);
        for (int city : {0, 1}) {
            f.preset(5);
            if (city) {
                f.cam.eye = position(37.793, -122.4, 3800);
                f.overhead();
            }
            auto eye = geographic(f.cam.eye);
            HudStats stats{unsigned(w), unsigned(h), eye.lat, eye.lon, eye.alt};
            stats.globe = true;
            stats.localHour = f.localTime();
            stats.bay = stats.swiss = stats.streaming = stats.forest = stats.nightRoads = stats.radiance =
                stats.oceanColour = stats.coastalSurvey = bool(city);
            for (auto panel :
                 {Panel::None, Panel::Search, Panel::Help, Panel::Environment, Panel::Tours, Panel::Point}) {
                ui.panel = panel;
                for (int tab = 0; tab < 3; tab++) {
                    ui.envTab = tab;
                    ui.pointX = ui.pointY = tab * .5f;
                    ui.stats = tab == 1;
                    ui.places.edit(tab == 2 ? std::string(64, 'W') : "");
                    auto vertices = makeHud(stats, ui, f);
                    ++cases;
                    maxVertices = std::max(maxVertices, vertices.size());
                    check(!vertices.empty() && vertices.size() <= hudCapacity && vertices.size() % 3 == 0,
                          "HUD fits vertex buffer");
                    for (const auto& v : vertices)
                        check(std::isfinite(v.x + v.y + v.u + v.v + v.a), "finite HUD");
                    for (const auto& control : ui.controls) {
                        auto b = control.bounds;
                        check(b.x >= 0 && b.y >= 0 && b.right() <= ui.width && b.bottom() <= ui.height,
                              "control outside display");
                        if (control.action == Action::PanelBody)
                            continue;
                        if (!ui.hit(b.cx(), b.cy()).matches(control)) {
                            std::cerr << "Hidden control " << int(control.action) << " in panel "
                                      << int(panel) << " at " << w << 'x' << h << '\n';
                            throw std::runtime_error("hidden control");
                        }
                    }
                }
            }
            stats.creditsOnly = true;
            auto credits = makeHud(stats, ui, f);
            check(!credits.empty() && ui.controls.empty(), "clean mode retains notices without hit targets");
        }
    }
    std::cout << cases << " layouts, " << maxVertices << " peak vertices.\n";
}
} // namespace

int main(int argc, char** argv) {
    try {
        Explorer ui(argc > 1 ? argv[1] : "data");
        lookup(ui.places);
        environment(ui);
        layout(ui);
        std::cout << "Explorer checks passed.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
