// Exercise the real viewer controls, swapchain and capture path. Run explicitly
// on a desktop with a Vulkan driver and the prepared terrain assets.
#include "input.hpp"
#include <SDL3/SDL_vulkan.h>
#ifdef _WIN32
#include <SDL3/SDL_main.h>
#endif
#include <iostream>
#include <stdexcept>
#include <string_view>

using namespace frog;
namespace fs = std::filesystem;
namespace {
void check(bool validation, bool highDensity) {
    fs::path data = FROG_DATA_DIR;
    fs::path output = highDensity ? ".build/interaction-retina" : ".build/interaction";
    fs::create_directories(output);
    auto planet = loadHeights(data, "planet");
    std::vector<uint16_t> alps, detail, bay;
    if (fs::exists(data / "bay.h16.bin"))
        bay = loadHeights(data, "bay");
    if (fs::exists(data / "alps.h16.bin"))
        alps = loadHeights(data, "alps");
    if (!alps.empty() && fs::exists(data / "swiss.h16.bin"))
        detail = loadHeights(data, "swiss");
    if (!SDL_Init(SDL_INIT_VIDEO))
        throw std::runtime_error(SDL_GetError());
    struct Quit {
        ~Quit() { SDL_Quit(); }
    } quit;
#ifdef FROG_VULKAN_LOADER
    if (!SDL_Vulkan_LoadLibrary(FROG_VULKAN_LOADER))
        throw std::runtime_error(SDL_GetError());
#endif
    SDL_WindowFlags flags = SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE;
    if (highDensity)
        flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
    SDL_Window* w = SDL_CreateWindow("Frog Engine input QA", 1200, 750, flags);
    if (!w)
        throw std::runtime_error(SDL_GetError());
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(w, SDL_DestroyWindow);
    TileSet pages({}, false, data / "starter", 0);
    Terrain chart{alps, detail, planet, &pages, bay};
    Gpu gpu(w, drawable(w), chart, data, FROG_SHADER_DIR, true, validation);
    chart.objects = gpu.objectLayer();
    Flight f(chart);
    Explorer ui(data);
    Input controls(w, f, ui);
    fs::path shot;
    auto need = [](bool value, const char* what) {
        if (!value)
            throw std::runtime_error(what);
    };
    auto send = [&](SDL_Event e) {
        need(SDL_PushEvent(&e), "queue event");
        need(controls.poll(gpu, shot, output), "handle event");
    };
    auto step = [&](int n) {
        for (int i = 0; i < n; ++i) {
            controls.advance(1. / 60.);
            auto [x, y] = gpu.size();
            pages.tick(f.tileCamera(), x, y, true, 1. / 60.);
            auto u =
                frameOf(f.cam, x, y, f.worldTime, f.hour, 1, f.debug, ui.env.date ? &*ui.env.date : nullptr);
            f.sky.apply(u, f.worldTime);
            ui.env.apply(u);
            u.bay.w = bay.empty() ? 0.f : 1.f;
            u.shadow.w = 1.f;
            u.stream.w = f.clouds ? 1.f : 0.f;
            u.stream.y = float(pages.stats().resident);
            u.eye.w = detail.empty() ? 0 : detailExtent;
            u.grid.w = alps.empty() ? 0 : 1;
            auto at = geographic(f.cam.eye);
            HudStats stats{x, y, at.lat, at.lon, at.alt, f.speedReadout, f.cam.yaw / rad};
            stats.globe = f.inMap();
            stats.creditsOnly = !f.showHud && !ui.searching();
            stats.clouds = f.clouds;
            stats.weather = weatherName(f.sky.closest());
            stats.destination = ui.destination ? &*ui.destination : nullptr;
            stats.streaming = true;
            stats.orbit = f.orbit.has_value();
            stats.walking = f.groundHeight.has_value();
            stats.view = f.view;
            stats.bay = !bay.empty() && u.site.w == 1;
            stats.paused = f.paused;
            stats.autoplay = f.autoplay;
            stats.tourSeconds = f.time;
            stats.debug = f.debug;
            stats.localHour = f.localTime();
            stats.traveling = f.journey.has_value();
            if (gpu.draw(u, visiblePatches(u), makeHud(stats, ui, f), shot, &pages).drawn) {
                pages.submitted();
                shot.clear();
            }
        }
    };
    auto key = [&](SDL_Keycode c) {
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.key = c;
        send(e);
    };
    auto click = [&](int clicks) {
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.x = 610;
        e.button.y = 355;
        e.button.clicks = clicks;
        send(e);
    };
    auto drag = [&](bool right) {
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_MOTION;
        e.motion.xrel = 60;
        e.motion.yrel = 90;
        e.motion.x = 670;
        e.motion.y = 445;
        e.motion.state = right ? SDL_BUTTON_MMASK : SDL_BUTTON_LMASK;
        send(e);
    };
    int logicalWidth{}, logicalHeight{};
    auto findControl = [&](Action action, int index = 0) {
        for (const auto& c : ui.controls)
            if (c.action == action && c.index == index)
                return c;
        throw std::runtime_error("missing control " + std::to_string(int(action)) + "/" +
                                 std::to_string(index));
    };
    auto press = [&](Control c, float fraction = .5f) {
        SDL_GetWindowSize(w, &logicalWidth, &logicalHeight);
        SDL_Event button{};
        button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        button.button.button = SDL_BUTTON_LEFT;
        button.button.clicks = 1;
        button.button.x = (c.bounds.x + c.bounds.w * fraction) * logicalWidth / ui.width;
        button.button.y = c.bounds.cy() * logicalHeight / ui.height;
        send(button);
        button.type = SDL_EVENT_MOUSE_BUTTON_UP;
        send(button);
    };
    auto height = [&]() { return geographic(f.cam.eye).alt; };
    need(f.globe.has_value(), "globe start");
    auto capture = [&](const char* name) {
        shot = output / name;
        step(2);
        need(shot.empty(), "capture presented");
    };
    auto tap = [&](Action action, int index = 0) {
        press(findControl(action, index));
        step(2);
    };
    capture("explorer.png");
    need(!ui.controls.empty() && ui.labels, "visible map");
    const auto eye = f.cam.eye;
    if (fs::exists(data / "places.tsv")) {
        auto spot = findControl(Action::Label);
        press(spot);
        step(2);
        need(f.journey && ui.destination && ui.destination->name == spot.place->name, "click city name");
        tap(Action::Stop);
        need(!f.journey && f.inMap(), "interrupt trip");
        key(SDLK_5);
        step(2);
    }
    auto mouseButton = [&](Uint32 type, Uint8 which, float x, float y) {
        SDL_Event ev{};
        ev.type = type;
        ev.button.x = x;
        ev.button.y = y;
        ev.button.button = which;
        ev.button.clicks = 1;
        send(ev);
    };
    auto motion = [&](float x, float y, float dx, float dy, SDL_MouseButtonFlags state) {
        SDL_Event ev{};
        ev.type = SDL_EVENT_MOUSE_MOTION;
        ev.motion.x = x;
        ev.motion.y = y;
        ev.motion.xrel = dx;
        ev.motion.yrel = dy;
        ev.motion.state = state;
        send(ev);
    };
    mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT, 600, 375);
    mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_RIGHT, 600, 375);
    step(2);
    need(ui.panel == Panel::Point && std::abs(ui.point.lat - 29.) < .0001 &&
             std::abs(ui.point.lon - 13.) < .0001,
         "inspect map point");
    capture("point.png");
    tap(Action::GroundHere);
    need(f.groundHeight && std::abs(f.cam.pitch) < 1.e-5, "enter ground view");
    tap(Action::Back);
    step(25);
    need(f.inMap() && !f.groundHeight, "return from ground view");
    key(SDLK_5);
    step(2);
    mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT, 600, 375);
    motion(600, 295, 0, -80, SDL_BUTTON_RMASK);
    mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_RIGHT, 600, 295);
    step(25);
    need(ui.panel == Panel::None && f.mapTilt() > 5. && height() < 12000000., "right drag zoom and tilt");
    key(SDLK_R);
    step(25);
    need(f.mapTilt() < 1. && std::abs(f.cam.yaw) < .01, "reset north and tilt");
    key(SDLK_5);
    step(2);
    SDL_SetModState(SDL_KMOD_SHIFT);
    mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 600, 375);
    motion(665, 475, 65, 100, SDL_BUTTON_LMASK);
    mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, 665, 475);
    SDL_SetModState(SDL_KMOD_NONE);
    step(3);
    need(f.inMap() && f.mapTilt() > 20. && std::abs(f.cam.yaw) > .1, "Shift-drag rotates and tilts");
    tap(Action::Compass);
    step(26);
    need(f.mapTilt() > 20. && std::abs(f.cam.yaw) < .01, "compass keeps tilt while restoring north");
    key(SDLK_U);
    step(26);
    need(f.mapTilt() < 1., "U levels a tilted map");
    key(SDLK_5);
    step(1);
    key(SDLK_RIGHT);
    step(2);
    need(geographic(f.cam.eye).lon > 13., "right arrow pans on the map");
    auto fixed = f.cam.eye;
#ifdef __APPLE__
    SDL_SetModState(SDL_KMOD_GUI);
#else
    SDL_SetModState(SDL_KMOD_CTRL);
#endif
    mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 600, 375);
    motion(649, 315, 49, -60, SDL_BUTTON_LMASK);
    mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, 649, 315);
    SDL_SetModState(SDL_KMOD_NONE);
    step(2);
    need(length(f.cam.eye - fixed) < .01 && f.cam.pitch > -89. * rad, "look around without moving the eye");
    mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 600, 375);
    motion(630, 395, 30, 20, SDL_BUTTON_LMASK);
    mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, 630, 395);
    step(3);
    need(f.inMap() && length(f.cam.eye - fixed) > 10., "normal drag pans after a look");
    key(SDLK_5);
    step(2);
    tap(Action::Labels);
    need(!ui.labels, "hide labels");
    tap(Action::Labels);
    tap(Action::Environment);
    need(ui.panel == Panel::Environment, "time panel");
    capture("clock.png");
    auto bar = findControl(Action::Clock).bounds;
    float sx = bar.cx() * 1200 / ui.width, sy = bar.cy() * 750 / ui.height;
    mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, sx, sy);
    motion(0, 400, -sx, 400 - sy, SDL_BUTTON_LMASK);
    mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, 0, 400);
    step(2);
    need(f.localTime() < .01 && f.inMap() && length(f.cam.eye - eye) < .01,
         "drag beyond slider keeps capture");
    capture("midnight.png");
    tap(Action::Daylight, 1);
    need(std::abs(f.localTime() - 12.) < .001, "set noon");
    capture("noon.png");
    tap(Action::EnvTab, 1);
    press(findControl(Action::Cover), .01f);
    capture("clear-cover.png");
    press(findControl(Action::Cover), .99f);
    capture("full-cover.png");
    tap(Action::AtmosphereAuto);
    tap(Action::EnvTab, 0);
    tap(Action::TimeStep, 1);
    need(std::abs(f.localTime() - 12.25) < .001, "time increment");
    tap(Action::Cycle);
    step(4);
    need(f.cycle && f.localTime() > 12.25, "play clock");
    press(findControl(Action::Clock), .5f);
    step(2);
    need(!f.cycle && std::abs(f.localTime() - 12.) < .02, "scrub stops playback");
    press(findControl(Action::Date), .02f);
    step(1);
    need(ui.env.date && ui.env.date->declination < -21., "choose January");
    tap(Action::Daylight, 2);
    need(f.localTime() < 18. && f.localTime() > 16.5, "winter sunset");
    capture("winter.png");
    tap(Action::EnvTab, 1);
    tap(Action::Weather, int(Weather::Storm));
    need(f.sky.to == Weather::Storm && f.clouds, "weather choice");
    press(findControl(Action::Cover), .55f);
    press(findControl(Action::Fog), .33f);
    step(3);
    need(ui.env.cover && ui.env.fog, "cover and haze controls");
    capture("weather.png");
    tap(Action::AtmosphereAuto);
    need(!ui.env.cover && !ui.env.fog, "weather reset");
    tap(Action::Clouds);
    tap(Action::Lightning);
    need(!f.clouds && !ui.env.lightning, "clouds and lightning");
    tap(Action::Clouds);
    tap(Action::Lightning);
    tap(Action::EnvTab, 2);
    press(findControl(Action::Speed), .34f);
    press(findControl(Action::Direction), .5f);
    step(1);
    need(ui.env.customWind && std::abs(ui.env.direction - 180.) < .01 && ui.env.speed > 10., "wind sliders");
    tap(Action::Waves);
    need(!ui.env.waves, "waves");
    capture("wind.png");
    tap(Action::WindAuto);
    need(!ui.env.customWind, "release wind override");
    tap(Action::Waves);
    tap(Action::Close);
    need(ui.panel == Panel::None && length(f.cam.eye - eye) < .01, "controls never move map");
    tap(Action::Environment);
    tap(Action::EnvTab, 0);
    tap(Action::ResetDate);
    need(!ui.env.date, "reset sun path");
    tap(Action::Close);
    tap(Action::Tours);
    capture("tours.png");
    tap(Action::Preset, worldView);
    need(f.autoplay && f.view == worldView, "start tour from menu");
    tap(Action::Pause);
    need(f.paused, "pause button");
    tap(Action::Chapter, 1);
    need(f.time > 0 && f.paused, "next chapter while paused");
    capture("paused.png");
    tap(Action::Back);
    need(f.inMap() && !f.paused, "return to map");
    key(SDLK_5);
    step(1);
    tap(Action::Help);
    capture("help.png");
    key(SDLK_ESCAPE);
    step(1);
    need(ui.panel == Panel::None, "dismiss panel");
    tap(Action::Tilt);
    step(25);
    need(f.mapTilt() > 40., "3D");
    tap(Action::Tilt);
    step(25);
    need(f.mapTilt() < 1., "2D");
    tap(Action::Zoom, 1);
    step(40);
    need(height() < 9000000., "zoom button");
    key(SDLK_5);
    step(2);
    auto prev = f.cam.eye;
    click(1);
    drag(false);
    step(2);
    need(length(f.cam.eye - prev) > 100000., "left drag globe");
    click(2);
    step(24);
    need(height() < 5200000., "double click zoom");
    double h = height();
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.y = 5;
    e.wheel.mouse_x = 610;
    e.wheel.mouse_y = 350;
    send(e);
    step(25);
    need(height() < h * .5, "wheel zoom");
    h = height();
    e = {};
    e.type = SDL_EVENT_PINCH_UPDATE;
    e.pinch.scale = 1.15;
    send(e);
    step(24);
    need(height() < h * .95, "trackpad zoom");
    drag(true);
    step(4);
    need(f.orbit && f.cam.pitch > -89. * rad, "tilt");
    key(SDLK_G);
    step(1);
    need(f.globe.has_value(), "return to map");
    key(SDLK_6);
    step(10);
    key(SDLK_SPACE);
    prev = f.cam.eye;
    step(2);
    need(length(f.cam.eye - prev) < 1.e-6, "pause");
    key(SDLK_F7);
    step(2);
    need(f.view == 16 && f.autoplay && geographic(f.cam.eye).lon < -159., "coastal flight shortcut");
    key(SDLK_7);
    f.time = 51.;
    step(28);
    if (fs::exists(data / "starter/11"))
        need(pages.stats().resident > 0, "local seed");
    key(SDLK_C);
    key(SDLK_H);
    key(SDLK_TAB);
    key(SDLK_T);
    key(SDLK_L);
    key(SDLK_F5);
    need(f.view == 7 && f.cycle && !f.clouds && !f.showHud && f.debug == 1, "shortcuts");
    key(SDLK_1);
    step(1);
    key(SDLK_O);
    step(3);
    need(f.orbit.has_value(), "Alpine orbit");
    if (!SDL_SetWindowSize(w, 960, 600))
        throw std::runtime_error(SDL_GetError());
    SDL_SyncWindow(w);
    e = {};
    e.type = SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED;
    send(e);
    step(3);
    key(SDLK_F12);
    auto path = shot;
    step(3);
    need(gpu.size().width == drawable(w).width && fs::exists(path) && fs::file_size(path) > 1000,
         "resized capture");
    key(SDLK_8);
    step(3);
    need(f.autoplay && f.view == 8, "night");
    key(SDLK_L);
    key(SDLK_L);
    key(SDLK_L);
    key(SDLK_C);
    key(SDLK_H);
    key(SDLK_H);
    key(SDLK_5);
    step(2);
    shot = output / "launch.png";
    step(2);
    auto input = [&](const char* query) {
        SDL_Event e{};
        e.type = SDL_EVENT_TEXT_INPUT;
        e.text.text = query;
        send(e);
    };
    key(SDLK_F);
    step(1);
    need(ui.searching(), "start input");
    shot = output / "find.png";
    step(2);
    if (fs::exists(data / "places.tsv")) {
        input("Lxndon");
        key(SDLK_HOME);
        key(SDLK_RIGHT);
        key(SDLK_DELETE);
        input("o");
        need(ui.places.text() == "London" && ui.places.cursor() == 2, "edit a search in place");
        key(SDLK_END);
        key(SDLK_DOWN);
        need(ui.places.current() && ui.places.current()->region == "Canada", "Canadian London");
    }
    shot = output / "london.png";
    step(2);
    key(SDLK_ESCAPE);
    need(!ui.searching(), "escape search");
    key(SDLK_F);
    input(fs::exists(data / "places.tsv") ? "miLan" : "45.47,9.203");
    key(SDLK_RETURN);
    step(22);
    need(!ui.searching() && f.journey, "begin flight");
    step(350);
    auto g = geographic(f.cam.eye);
    need(f.globe && std::abs(g.lat - 45.47) < .01 && std::abs(g.lon - 9.203) < .01, "arrived at Milan");
    shot = output / "milan.png";
    step(2);
    tap(Action::Tilt);
    step(30);
    capture("milan-3d.png");
    need(f.inMap() && f.mapTilt() > 40., "3D Milan");
    auto start = f.cam.eye;
    mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 485, 300);
    motion(565, 360, 80, 60, SDL_BUTTON_LMASK);
    mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, 565, 360);
    step(2);
    need(length(start - f.cam.eye) > 50. && f.inMap() && f.mapTilt() > 30., "pan after tilt");
    key(SDLK_U);
    step(30);
    need(f.mapTilt() < 1., "top down without leaving map");
    if (!SDL_SetWindowSize(w, 640, 440))
        throw std::runtime_error(SDL_GetError());
    SDL_SyncWindow(w);
    e = {};
    e.type = SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED;
    send(e);
    step(2);
    tap(Action::Environment);
    capture("compact-time.png");
    tap(Action::EnvTab, 1);
    capture("compact-weather.png");
    tap(Action::Close);
    tap(Action::Search);
    input("35.361, 138.727");
    shot = output / "compact.png";
    step(2);
    SDL_GetWindowSize(w, &logicalWidth, &logicalHeight);
    press(findControl(Action::Result));
    need(!ui.searching() && f.journey && std::abs(geographic(f.journey->finish.eye).lat - 35.361) < .001,
         "retina click");
    key(SDLK_6);
    step(2);
    need(f.autoplay && !f.journey, "route interrupts flight");
    key(SDLK_9);
    step(3);
    need(f.autoplay && f.view == 9, "Fuji orbit");
    if (!bay.empty()) {
        key(SDLK_0);
        key(SDLK_RIGHT);
        key(SDLK_RIGHT);
        step(4);
        need(f.autoplay && f.view == 0 && f.time >= 29 && f.time < 30 && height() < 210, "downtown chapter");
        need(gpu.objects().buildings > 100 && gpu.objects().boats > 0, "Bay draw lists");
        key(SDLK_SPACE);
        key(SDLK_LEFT);
        step(3);
        need(f.paused && f.time == 20. && f.worldTime == 20., "paused seek");
        key(SDLK_SPACE);
        for (int i = 0; i < 7; i++)
            key(SDLK_RIGHT);
        step(4);
        need(f.time >= 105 && f.time < 106 && gpu.objects().cars > 0, "bridge traffic");
        f.cam.eye = position(37.7898, -122.395333, 510);
        f.cam.pitch = -90. * rad;
        e = {};
        e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.clicks = 2;
        e.button.x = logicalWidth * .5f;
        e.button.y = logicalHeight * .5f;
        send(e);
        need(f.orbit && f.orbit->object && f.orbit->object->name == "181 Fremont",
             "pick a tower through SDL");
        drag(false);
        step(4);
        need(f.orbit && dot(unit(f.orbit->focus - f.cam.eye), f.cam.forward()) > 1. - 1e-9,
             "orbit keeps tower centered");
        key(SDLK_5);
        step(4);
        need(f.globe && !gpu.objects().triangles, "leave city");
    }
    gpu.idle();
    std::cout << "SDL and swapchain checks passed, " << pages.stats().loaded << " tiles.\n";
}
} // namespace
int main(int argc, char** argv) {
    try {
        bool validation{}, highDensity{};
        for (int i = 1; i < argc; ++i) {
            validation |= std::string_view(argv[i]) == "--validation";
            highDensity |= std::string_view(argv[i]) == "--retina";
        }
        check(validation, highDensity);
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
