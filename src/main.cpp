#include "gpu.hpp"
#include "world.hpp"
#include "hud.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <algorithm>
#include <chrono>
#include <charconv>
#include <limits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

namespace frog {
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
double ms(Clock::duration elapsed) {
    return std::chrono::duration<double, std::milli>(elapsed).count();
}
struct Options {
    Size size{1440, 900};
    fs::path data = FROG_DATA_DIR, shaders = FROG_SHADER_DIR, still, sequence, captures = "captures";
#ifdef FROG_VULKAN_LOADER
    fs::path loader = FROG_VULKAN_LOADER;
#endif
    bool detail = true, cull = true, orbit = false;
    double hz = 30;
    int view = 1, frames = 0, bench = 0, debug = 0;
    double seconds = 0;
    std::optional<double> fov;
    std::optional<double> hour;
    float exposure = 1;
    bool showHud = true, help = false, vsync = true, validation = false, retina = false, paused = false;
    std::optional<Camera> camera;
    bool headless() const { return bench || !still.empty() || !sequence.empty(); }
};
void usage() {
    std::puts("Frog Engine | Alpine flight\n"
              "  ./run.sh [--view 1..4] [--hour 5..19] [--size 1440x900] [--retina] [--no-vsync]\n"
              "           [--time SECONDS] [--fov DEGREES] [--exposure SCALE] [--orbit] [--paused] [--clean] "
              "[--help-panel]\n"
              "           [--at LAT LON METRES HEADING PITCH] [--lod|--bare] [--validation]\n"
              "           [--still PATH.png] [--bench FRAMES] [--frames N] [--data DIRECTORY]\n"
              "           [--sequence DIR --frames N --hz 30] [--no-detail] [--no-cull]\n"
              "H toggles the controls. Use --still or --bench for an offscreen Vulkan run.");
}
Options parse(int argc, char** argv) {
    Options opts;
#ifdef __APPLE__
    uint32_t len = 0;
    _NSGetExecutablePath(nullptr, &len);
    std::vector<char> path(len);
    if (_NSGetExecutablePath(path.data(), &len) == 0) {
        auto contents = fs::canonical(path.data()).parent_path().parent_path();
        auto resources = contents / "Resources";
        auto manifest = resources / "vulkan/icd.d/libkosmickrisp_icd.json";
        if (fs::exists(manifest)) {
            opts.data = resources / "data";
            opts.shaders = resources / "shaders";
            opts.loader = contents / "Frameworks/libvulkan.1.dylib";
            setenv("VK_DRIVER_FILES", manifest.c_str(), 1);
            if (const char* home = std::getenv("HOME"))
                opts.captures = fs::path(home) / "Pictures" / "Frog Engine";
        }
    }
#endif
    for (int i = 1; i < argc; i++) {
        std::string arg(argv[i]);
        auto value = [&]() -> std::string {
            if (++i == argc)
                throw std::runtime_error("Missing value after " + arg);
            return argv[i];
        };
        auto count = [&]() {
            auto text = value();
            int n{};
            auto end = text.data() + text.size();
            auto result = std::from_chars(text.data(), end, n);
            if (result.ec != std::errc{} || result.ptr != end || n < 1 ||
                n > std::numeric_limits<int>::max() - 24)
                throw std::runtime_error("Expected a positive integer for " + arg);
            return n;
        };
        auto number = [&]() {
            auto val = value();
            size_t end = 0;
            double n = std::stod(val, &end);
            if (!std::isfinite(n) || end != val.size())
                throw std::runtime_error("Invalid number for " + arg);
            return n;
        };
        if (arg == "--help" || arg == "-h") {
            usage();
            std::exit(0);
        } else if (arg == "--data")
            opts.data = value();
        else if (arg == "--still")
            opts.still = value();
        else if (arg == "--sequence")
            opts.sequence = value();
        else if (arg == "--hz")
            opts.hz = number();
        else if (arg == "--orbit")
            opts.orbit = true;
        else if (arg == "--no-detail")
            opts.detail = false;
        else if (arg == "--no-cull")
            opts.cull = false;
        else if (arg == "--view")
            opts.view = count();
        else if (arg == "--frames")
            opts.frames = count();
        else if (arg == "--bench")
            opts.bench = count();
        else if (arg == "--fov")
            opts.fov = number();
        else if (arg == "--time")
            opts.seconds = number();
        else if (arg == "--hour")
            opts.hour = number();
        else if (arg == "--exposure")
            opts.exposure = float(number());
        else if (arg == "--clean")
            opts.showHud = false;
        else if (arg == "--help-panel")
            opts.help = true;
        else if (arg == "--validation")
            opts.validation = true;
        else if (arg == "--no-vsync")
            opts.vsync = false;
        else if (arg == "--retina")
            opts.retina = true;
        else if (arg == "--paused")
            opts.paused = true;
        else if (arg == "--lod")
            opts.debug = 1;
        else if (arg == "--bare")
            opts.debug = 2;
        else if (arg == "--at") {
            Camera custom;
            const double lat = number(), lon = number(), alt = number();
            custom.eye = position(lat, lon, alt);
            if (std::max(std::abs(custom.eye.x), std::abs(custom.eye.z)) > flightBound)
                throw std::runtime_error("Requested camera is outside the Alpine flight area.");
            custom.yaw = rad * number();
            custom.pitch = rad * number();
            opts.camera = custom;
        } else if (arg == "--size") {
            char extra;
            if (std::sscanf(value().c_str(), "%ux%u%c", &opts.size.width, &opts.size.height, &extra) != 2 ||
                opts.size.width < 320 || opts.size.height < 240 || opts.size.width > 8192 ||
                opts.size.height > 8192)
                throw std::runtime_error("Expected --size WIDTHxHEIGHT, between 320x240 and 8192x8192");
        } else
            throw std::runtime_error("Unknown option " + arg);
    }
    if ((opts.fov && (*opts.fov < 20 || *opts.fov > 100)) || opts.view < 1 || opts.view > 4 ||
        !std::isfinite(opts.exposure) || opts.exposure <= 0 ||
        (opts.hour && (*opts.hour < 5 || *opts.hour > 19)))
        throw std::runtime_error("Option out of range, see --help");
    if (opts.hz < 1 || opts.hz > 240 || (!opts.sequence.empty() && opts.frames <= 0))
        throw std::runtime_error("Use --sequence DIR --frames N and --hz 1..240");
    if (int(!opts.sequence.empty()) + int(!opts.still.empty()) + int(opts.bench != 0) > 1)
        throw std::runtime_error("Pick one of --still, --bench, or --sequence");
    return opts;
}

double presetHour(int view) {
    constexpr double hours[] = {17., 17., 7.4, 14.5, 18.9};
    return hours[view];
}

struct Flight {
    int view, debug;
    double time, hour;
    bool autoplay, showHud, help, cycle = false;
    double speed = 190, solarRate = 0.35;
    std::optional<double> fov;
    Camera cam{};
    Terrain terrain;
    std::optional<Orbit> orbit;
    Vec3 velocity{};
    double speedReadout = 0;
    Flight(const Options& o, Terrain chart)
        : view(o.view), debug(o.debug), time(o.seconds), hour(o.hour.value_or(presetHour(o.view))),
          autoplay(!o.paused && !o.camera), showHud(o.showHud), help(o.help),
          cam(o.camera.value_or(tour(view, time))), terrain(chart) {
        cam.constrain(terrain);
        if (o.fov)
            zoom(*o.fov);
        if (o.orbit)
            toggleOrbit();
    }
    bool focus(double x, double y, double aspect) {
        auto pick = Orbit::pick(cam, terrain, x, y, aspect);
        if (!pick)
            return false;
        orbit = pick;
        orbit->apply(cam, terrain, 0);
        velocity = {};
        autoplay = false;
        return true;
    }
    void toggleOrbit() {
        if (orbit) {
            orbit.reset();
            return;
        }
        if (focus(0, 0, 1))
            return;
        // The horizon or sky is at the centre. Look for terrain lower in the frame.
        if (focus(0, .8, 1))
            return;
        auto down = cam;
        down.pitch = -89.8 * rad;
        orbit = Orbit::pick(down, terrain, 0, 0, 1.);
        if (orbit) {
            orbit->apply(cam, terrain, 0);
            velocity = {};
            autoplay = false;
        }
    }
    void zoom(double degrees) {
        fov = std::clamp(degrees, 20., 100.) * rad;
        cam.fov = *fov;
    }
    void preset(int id) {
        fov.reset();
        orbit.reset();
        view = id;
        time = 0;
        hour = presetHour(view);
        cycle = false;
        cam = tour(id, 0);
        autoplay = true;
        velocity = {};
    }
    void look(double x, double y) {
        autoplay = false;
        if (orbit) {
            orbit->drag(x, y);
            return;
        }
        const double rate = .003 * cam.fov / (55 * rad);
        cam.yaw += x * rate;
        cam.pitch -= y * rate;
    }
    void tick(double dt, Vec3 movement, bool boost) {
        const auto previous = cam.eye;
        if (length(movement) > 0) {
            autoplay = false;
            orbit.reset();
        }
        Vec3 wanted = unit(cam.forward() * movement.z + cam.right() * movement.x + Vec3{0, movement.y, 0});
        if (orbit) {
            orbit->apply(cam, terrain, dt);
        } else if (autoplay) {
            time += dt;
            cam = tour(view, time);
            if (fov)
                cam.fov = *fov;
            velocity = {};
        } else {
            velocity =
                velocity + (wanted * (speed * (boost ? 6. : 1.)) - velocity) * (1. - std::exp(-dt * 9.));
            cam.eye = cam.eye + velocity * dt;
        }
        if (cycle) {
            hour += solarRate * dt;
            if (hour >= 19. || hour <= 5.) {
                solarRate = hour >= 19. ? -0.35 : 0.35;
                hour = std::clamp(hour, 5., 19.);
            }
        }
        if (!orbit)
            cam.constrain(terrain);
        speedReadout = dt > 0 ? length(cam.eye - previous) / dt : 0;
    }
};
Size drawable(SDL_Window* win) {
    int w{}, h{};
    SDL_GetWindowSizeInPixels(win, &w, &h);
    return {uint32_t(std::max(0, w)), uint32_t(std::max(0, h))};
}
bool poll(SDL_Window* window, Flight& flight, Gpu& gpu, fs::path& shot, const fs::path& captures) {
    SDL_Event ev;
    bool resize = false;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_EVENT_QUIT || ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
            return false;
        if (ev.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)
            resize = true;
        if (ev.type == SDL_EVENT_MOUSE_MOTION && (ev.motion.state & (SDL_BUTTON_LMASK | SDL_BUTTON_RMASK)))
            flight.look(ev.motion.xrel, ev.motion.yrel);
        if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT &&
            ev.button.clicks == 2) {
            int w{}, h{};
            if (SDL_GetWindowSize(window, &w, &h) && w && h)
                flight.focus(2. * ev.button.x / w - 1., 2. * ev.button.y / h - 1., double(w) / h);
        }
        if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
            double amount = ev.wheel.y * (ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1);
            if (flight.orbit)
                flight.orbit->scroll(amount);
            else
                flight.speed = std::clamp(flight.speed * std::exp(.13 * amount), 1., 5000.);
        }
        if (ev.type != SDL_EVENT_KEY_DOWN || ev.key.repeat)
            continue;
        auto key = ev.key.key;
        if (key >= SDLK_1 && key <= SDLK_4) {
            flight.preset(int(key - SDLK_1) + 1);
            continue;
        }
        switch (key) {
        case SDLK_ESCAPE:
            return false;
        case SDLK_O:
            flight.toggleOrbit();
            break;
        case SDLK_SPACE:
            flight.orbit.reset();
            flight.autoplay = !flight.autoplay;
            break;
        case SDLK_H:
            flight.help = !flight.help;
            flight.showHud = true;
            break;
        case SDLK_TAB:
            flight.showHud = !flight.showHud;
            flight.help = false;
            break;
        case SDLK_L:
            flight.debug = (flight.debug + 1) % 3;
            break;
        case SDLK_EQUALS:
        case SDLK_KP_PLUS:
            flight.zoom(flight.cam.fov / rad - 5);
            break;
        case SDLK_MINUS:
        case SDLK_KP_MINUS:
            flight.zoom(flight.cam.fov / rad + 5);
            break;
        case SDLK_T:
            flight.cycle = !flight.cycle;
            break;
        case SDLK_LEFTBRACKET:
        case SDLK_RIGHTBRACKET:
            flight.cycle = false;
            flight.hour = std::clamp(flight.hour + (key == SDLK_LEFTBRACKET ? -.25 : .25), 5., 19.);
            break;
        case SDLK_F5:
            try {
                gpu.reload();
                std::puts("Reloaded SPIR-V");
            } catch (const std::exception& e) {
                std::fprintf(stderr, "%s\n", e.what());
            }
            break;
        case SDLK_F12:
            shot = captures /
                   ("alps-" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) +
                    ".png");
            break;
        default:
            break;
        }
    }
    if (resize)
        gpu.resize(drawable(window));
    return true;
}
std::vector<uint16_t> loadHeights(const fs::path& data, const std::string& id) {
    auto path = data / (id + ".h16.bin");
    if (!fs::exists(path) || !fs::exists(data / (id + ".rgba.bin")))
        throw std::runtime_error("Missing terrain in " + data.string() + ". Run uv run tools/alps.py first.");
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    std::vector<uint16_t> values(resolution * resolution);
    const auto bytes = std::streamsize(values.size() * sizeof(uint16_t));
    if (input.tellg() != bytes || !input.seekg(0).read(reinterpret_cast<char*>(values.data()), bytes))
        throw std::runtime_error("Invalid height map. Rebuild with tools/" + id + ".py.");
    return values;
}

struct Metrics {
    double fps{}, cpu{}, gpu{-1};
    void update(double work, double draw) {
        cpu = std::lerp(cpu, work, cpu > 0 ? .08 : 1.);
        if (draw > 0)
            gpu = std::lerp(gpu, draw, gpu > 0 ? .08 : 1.);
    }
};
double percentile(std::vector<double> values, double quantile) {
    if (values.empty())
        return -1;
    std::sort(values.begin(), values.end());
    return values[std::min(values.size() - 1, size_t(quantile * values.size()))];
}

int run(const Options& o, SDL_Window* window) {
    const auto start = Clock::now();
    const auto heights = loadHeights(o.data, "alps");
    std::vector<uint16_t> detail;
    if (o.detail && fs::exists(o.data / "swiss.h16.bin") && fs::exists(o.data / "swiss.rgba.bin")) {
        detail = loadHeights(o.data, "swiss");
        std::puts("Swiss inset: 6 m");
    }
    Gpu gpu(window, window ? drawable(window) : o.size, heights, detail, o.data, o.shaders, o.vsync,
            o.validation);
    Flight flight(o, {heights, detail});
    std::printf("Flight ready in %.0f ms | view %d | %.5f N %.5f E | %.0f m MSL\n", ms(Clock::now() - start),
                flight.view, latitude(flight.cam.eye.z), longitude(flight.cam.eye.x), flight.cam.eye.y);
    std::fflush(stdout);
    Metrics metrics;
    std::vector<double> frameMs, cpuMs, gpuMs;
    int frame = 0;
    const int warmup = o.bench ? 24 : 0;
    const int end = o.bench ? warmup + o.bench : o.frames ? o.frames : window ? 0 : 1;
    auto last = Clock::now(), sampleStart = last;
    fs::path shot;
    const bool sequence = !o.sequence.empty();
    int presented = 0;
    uint64_t triangles = 0;
    auto updateStart = last;
    while (!end || frame < end) {
        if (frame == warmup) {
            gpu.idle();
            sampleStart = Clock::now();
            last = sampleStart;
        }
        const auto begin = Clock::now();
        auto delta = ms(begin - last);
        last = begin;
        Vec3 movement{};
        bool boost = false;
        if (window) {
            if (!poll(window, flight, gpu, shot, o.captures))
                break;
            if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) {
                SDL_Delay(50);
                continue;
            }
            const bool* keys = SDL_GetKeyboardState(nullptr);
            movement = {double(keys[SDL_SCANCODE_D] - keys[SDL_SCANCODE_A]),
                        double(keys[SDL_SCANCODE_E] - keys[SDL_SCANCODE_Q]),
                        double(keys[SDL_SCANCODE_W] - keys[SDL_SCANCODE_S])};
            boost = keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT];
        }
        double dt = window ? std::min(.05, delta * .001) : o.bench && frame >= warmup ? 1. / 60. : 0;
        if (sequence && frame > 0)
            dt = 1. / o.hz;
        if (dt > 0)
            flight.tick(dt, movement, boost);
        if (!window && !o.bench && dt == 0 && flight.autoplay)
            flight.speedReadout = length(tour(flight.view, flight.time + .001).eye - flight.cam.eye) * 1000;
        auto [w, h] = gpu.size();
        const auto& cam = flight.cam;
        auto uniforms = frameOf(cam, w, h, flight.time, flight.hour, o.exposure, flight.debug);
        if (!detail.empty())
            uniforms.eye.w = detailExtent;
        auto patches = visiblePatches(uniforms, o.cull);
        // The FPS indicator measures presentations only. Still captures have no display refresh.
        HudStats stats{w,
                       h,
                       latitude(cam.eye.z),
                       longitude(cam.eye.x),
                       cam.eye.y,
                       flight.speedReadout,
                       cam.yaw / rad,
                       metrics.fps,
                       metrics.cpu,
                       metrics.gpu,
                       patches.size() * patchSide * patchSide * 2,
                       gpu.memoryMiB(),
                       flight.autoplay,
                       flight.help,
                       !flight.showHud,
                       !detail.empty(),
                       flight.orbit.has_value()};
        auto vertices = makeHud(stats);
        if (!window && frame + 1 == end)
            shot = o.still;
        if (sequence) {
            char name[48];
            std::snprintf(name, sizeof(name), "frame-%06d.png", frame);
            shot = o.sequence / name;
        }
        auto t = gpu.draw(uniforms, patches, vertices, shot);
        if (!t.drawn)
            continue;
        const bool saved = !shot.empty();
        shot.clear();
        const double wall = ms(Clock::now() - begin), work = std::max(0., wall - t.waitMs);
        if (window && frame > 0) {
            ++presented;
            if (ms(Clock::now() - updateStart) > 250) {
                metrics.fps = 1000. * presented / ms(Clock::now() - updateStart);
                updateStart = Clock::now();
                presented = 0;
            }
        } else if (window)
            updateStart = Clock::now();
        if (!saved)
            metrics.update(work, t.gpuMs);
        if (o.bench && frame >= warmup) {
            triangles += patches.size() * patchSide * patchSide * 2;
            frameMs.push_back(wall);
            cpuMs.push_back(work);
            if (t.gpuMs > 0)
                gpuMs.push_back(t.gpuMs);
        }
        ++frame;
    }
    auto remaining = gpu.idle();
    const double elapsed = ms(Clock::now() - sampleStart);
    if (o.bench) {
        gpuMs.insert(gpuMs.end(), remaining.begin(), remaining.end());
        std::printf("Average submitted terrain triangles: %.0f\n", double(triangles) / o.bench);
        std::printf("Offscreen, %d frames, %ux%u: %.1f fps | CPU p50 %.3f ms | GPU p50 %.3f ms p99 %.3f ms | "
                    "host p99 %.3f ms\n",
                    o.bench, o.size.width, o.size.height, 1000. * o.bench / elapsed, percentile(cpuMs, .5),
                    percentile(gpuMs, .5), percentile(gpuMs, .99), percentile(frameMs, .99));
    } else if (window) {
        std::printf("%d window frames in %.2f s, %.1f fps", frame, elapsed * .001, 1000. * frame / elapsed);
        if (metrics.gpu > 0)
            std::printf(", latest smoothed GPU %.2f ms", metrics.gpu);
        std::puts("");
    }
    return 0;
}
} // namespace frog

int main(int argc, char** argv) {
    try {
        auto options = frog::parse(argc, argv);
        if (options.headless())
            return frog::run(options, nullptr);
        if (!SDL_Init(SDL_INIT_VIDEO))
            throw std::runtime_error(SDL_GetError());
        struct SDLQuit {
            ~SDLQuit() { SDL_Quit(); }
        } lifetime;
#ifdef FROG_VULKAN_LOADER
        if (!SDL_Vulkan_LoadLibrary(options.loader.string().c_str()))
            throw std::runtime_error(SDL_GetError());
#endif
        auto flags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE;
        if (options.retina)
            flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
        std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
            SDL_CreateWindow("Frog Engine  /  Swiss Alps", options.size.width, options.size.height, flags),
            SDL_DestroyWindow);
        if (!window)
            throw std::runtime_error(SDL_GetError());
        SDL_SetWindowMinimumSize(window.get(), 640, 440);
        return frog::run(options, window.get());
    } catch (const std::exception& e) {
        std::fprintf(stderr, "frog: %s\n", e.what());
        return 1;
    }
}
