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
void check(bool validation) {
    fs::path data = FROG_DATA_DIR;
    fs::path output = ".build/interaction";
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
    SDL_Window* w = SDL_CreateWindow("Frog Engine input QA", 1200, 750,
                                     SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);
    if (!w)
        throw std::runtime_error(SDL_GetError());
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(w, SDL_DestroyWindow);
    TileSet pages({}, false, data / "starter", 0);
    Terrain chart{alps, detail, planet, &pages, bay};
    Gpu gpu(w, drawable(w), chart, data, FROG_SHADER_DIR, true, validation);
    chart.objects = gpu.objectLayer();
    Flight f(chart);
    Finder finder{Places(data)};
    fs::path shot;
    auto need = [](bool value, const char* what) {
        if (!value)
            throw std::runtime_error(what);
    };
    auto send = [&](SDL_Event e) {
        need(SDL_PushEvent(&e), "queue event");
        need(poll(w, f, gpu, shot, output, finder), "handle event");
    };
    auto step = [&](int n) {
        for (int i = 0; i < n; ++i) {
            if (!finder.open)
                f.tick(1. / 60., {}, false);
            auto [x, y] = gpu.size();
            pages.tick(f.tileCamera(), x, y, true, 1. / 60.);
            auto u = frameOf(f.cam, x, y, f.worldTime, f.hour, 1, f.debug);
            u.bay.w = bay.empty() ? 0.f : 1.f;
            u.shadow.w = 1.f;
            u.stream.w = f.clouds ? 1.f : 0.f;
            u.stream.y = float(pages.stats().resident);
            u.eye.w = detail.empty() ? 0 : detailExtent;
            u.grid.w = alps.empty() ? 0 : 1;
            auto at = geographic(f.cam.eye);
            HudStats stats{x, y, at.lat, at.lon, at.alt, f.speedReadout, f.cam.yaw / rad};
            stats.search = finder.open ? &finder.places : nullptr;
            stats.globe = f.globe.has_value();
            stats.view = f.view;
            stats.bay = !bay.empty() && u.site.w == 1;
            stats.paused = f.paused;
            stats.autoplay = f.autoplay;
            stats.tourSeconds = f.time;
            stats.help = f.help;
            stats.debug = f.debug;
            stats.localHour = f.localTime();
            stats.traveling = f.journey.has_value();
            if (gpu.draw(u, visiblePatches(u), makeHud(stats), shot, &pages).drawn) {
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
        e.motion.state = right ? SDL_BUTTON_RMASK : SDL_BUTTON_LMASK;
        send(e);
    };
    auto height = [&]() { return geographic(f.cam.eye).alt; };
    need(f.globe.has_value(), "globe start");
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
    need(finder.open, "start input");
    shot = output / "find.png";
    step(2);
    if (fs::exists(data / "places.tsv")) {
        input("London");
        key(SDLK_DOWN);
        need(finder.places.current() && finder.places.current()->region == "Canada", "Canadian London");
    }
    shot = output / "london.png";
    step(2);
    key(SDLK_ESCAPE);
    need(!finder.open, "escape search");
    key(SDLK_F);
    input(fs::exists(data / "places.tsv") ? "miLan" : "45.47,9.203");
    key(SDLK_RETURN);
    step(22);
    need(!finder.open && f.journey, "begin flight");
    step(350);
    auto g = geographic(f.cam.eye);
    need(f.globe && std::abs(g.lat - 45.47) < .01 && std::abs(g.lon - 9.203) < .01, "arrived at Milan");
    shot = output / "milan.png";
    step(2);
    if (!SDL_SetWindowSize(w, 640, 440))
        throw std::runtime_error(SDL_GetError());
    SDL_SyncWindow(w);
    e = {};
    e.type = SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED;
    send(e);
    step(2);
    key(SDLK_F);
    input("35.361, 138.727");
    shot = output / "compact.png";
    step(2);
    int logicalWidth{}, logicalHeight{};
    SDL_GetWindowSize(w, &logicalWidth, &logicalHeight);
    auto at = drawable(w);
    int rowY = 0;
    while (rowY < logicalHeight &&
           searchRow(at.width, at.height, at.width * .5f, rowY * float(at.height) / logicalHeight) != 0)
        ++rowY;
    need(rowY < logicalHeight, "coordinate result hit box");
    e = {};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = logicalWidth * .5f;
    e.button.y = float(rowY) + 3;
    e.button.clicks = 1;
    send(e);
    need(!finder.open && f.journey && std::abs(geographic(f.journey->finish.eye).lat - 35.361) < .001,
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
        check(argc > 1 && std::string_view(argv[1]) == "--validation");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
