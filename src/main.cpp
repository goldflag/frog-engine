#include "input.hpp"
#include "bay_flight.hpp"
#ifdef _WIN32
#include <SDL3/SDL_main.h>
#endif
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
#include <iomanip>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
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
fs::path utf8Path(const std::string& bytes) {
    return fs::path(std::u8string_view(reinterpret_cast<const char8_t*>(bytes.data()), bytes.size()));
}
fs::path cachePath() {
#ifdef __APPLE__
    if (const char* home = std::getenv("HOME"))
        return fs::path(home) / "Library/Caches/Frog Engine/tiles-v1";
#elif defined(_WIN32)
    if (const wchar_t* base = _wgetenv(L"LOCALAPPDATA"))
        return fs::path(base) / "Frog Engine/tiles-v1";
#else
    if (const char* dir = std::getenv("XDG_CACHE_HOME"))
        return fs::path(dir) / "frog-engine/tiles-v1";
    if (const char* home = std::getenv("HOME"))
        return fs::path(home) / ".cache/frog-engine/tiles-v1";
#endif
    return ".build/tiles";
}
struct Options {
    Size size{1440, 900};
    fs::path data = FROG_DATA_DIR, shaders = FROG_SHADER_DIR, still, sequence, raw, captures = "captures";
#ifdef FROG_VULKAN_LOADER
    fs::path loader = FROG_VULKAN_LOADER;
#endif
    bool detail = true, cull = true, orbit = false;
    fs::path cache = cachePath(), trace, poses;
    enum class Source { Auto, Base, Offline, Live } source = Source::Auto;
    double hz = 30, wait = -1;
    int diskMiB = 1024, msaa = 0;
    bool alps = true, clouds = true, city = true, trees = true, shadows = true, traffic = true;
    int view = -1, frames = 0, bench = 0, debug = 0;
    double seconds = 0;
    std::optional<double> fov;
    std::optional<double> hour;
    float exposure = 1;
    bool showHud = true, help = false, vsync = true, validation = false, retina = false, paused = false;
    std::optional<Camera> camera;
    std::optional<std::string> place;
    bool headless() const { return bench || !still.empty() || !sequence.empty() || !raw.empty(); }
};
void usage() {
    std::puts(
        "Frog Engine | Earth\n"
        "  ./run.sh [--view 0..9] [--chapters] [--hour 0..24] [--size 1440x900] [--retina] [--no-vsync]\n"
        "           [--time SECONDS] [--fov DEGREES] [--exposure SCALE] [--orbit] [--paused] [--clean] "
        "[--help-panel]\n"
        "           [--at LAT LON METRES HEADING PITCH | --place NAME] [--lod|--bare] [--validation]\n"
        "           [--still PATH.png] [--bench FRAMES [--trace FILE.csv]] [--frames N] [--data DIRECTORY] "
        "[--shaders DIRECTORY]\n"
        "           [--sequence DIR|--raw FILE.bgra  --frames N --hz 30] [--poses FILE.csv]\n"
        "           [--no-detail] [--no-cull]\n"
        "           [--stream|--offline|--no-stream] [--cache DIR] [--disk-mib N] [--wait-tiles SEC]\n"
        "           [--pages] [--no-alps] [--no-clouds] [--no-city] [--no-trees] [--no-shadows] "
        "[--no-traffic] [--msaa 1|2|4|8]\n"
        "Views 0 San Francisco, 5 globe, 6 descent, 7 Milan flight, 8 night lights, 9 Mount Fuji. Views 1-4 "
        "Swiss Alps.\n"
        "F finds a place. H toggles controls. Use --still or --bench for an offscreen Vulkan run.");
}
Options parse(int argc, char** argv) {
    Options opts;
#ifdef _WIN32
    if (auto path = SDL_GetBasePath()) {
        auto root = utf8Path(path);
        if (fs::exists(root / "data"))
            opts.data = root / "data";
        opts.shaders = root / "shaders";
    }
#endif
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
        auto count = [&](bool allowZero = false) {
            auto text = value();
            int n{};
            auto end = text.data() + text.size();
            auto result = std::from_chars(text.data(), end, n);
            if (result.ec != std::errc{} || result.ptr != end || n < (allowZero ? 0 : 1) ||
                n > std::numeric_limits<int>::max() - 24)
                throw std::runtime_error(
                    (allowZero ? "Expected a nonnegative integer for " : "Expected a positive integer for ") +
                    arg);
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
        if (arg == "--chapters") {
            for (const auto& chapter : bayChapters)
                std::printf("%.0f\t%s\n", chapter.second, chapter.name);
            std::exit(0);
        }
        if (arg == "--help" || arg == "-h") {
            usage();
            std::exit(0);
        } else if (arg == "--data")
            opts.data = utf8Path(value());
        else if (arg == "--shaders")
            opts.shaders = utf8Path(value());
        else if (arg == "--stream")
            opts.source = Options::Source::Live;
        else if (arg == "--offline")
            opts.source = Options::Source::Offline;
        else if (arg == "--no-stream")
            opts.source = Options::Source::Base;
        else if (arg == "--cache")
            opts.cache = utf8Path(value());
        else if (arg == "--place")
            opts.place = value();
        else if (arg == "--msaa") {
            opts.msaa = count();
            if (opts.msaa != 1 && opts.msaa != 2 && opts.msaa != 4 && opts.msaa != 8)
                throw std::runtime_error("MSAA must be 1, 2, 4 or 8");
        } else if (arg == "--disk-mib")
            opts.diskMiB = count(true);
        else if (arg == "--wait-tiles") {
            opts.wait = number();
            if (opts.wait < 0 || opts.wait > 600.)
                throw std::runtime_error("Use --wait-tiles 0 through 600 seconds");
        } else if (arg == "--no-clouds")
            opts.clouds = false;
        else if (arg == "--pages")
            opts.debug = 3;
        else if (arg == "--no-alps")
            opts.alps = false;
        else if (arg == "--trace")
            opts.trace = utf8Path(value());
        else if (arg == "--poses")
            opts.poses = utf8Path(value());
        else if (arg == "--still")
            opts.still = utf8Path(value());
        else if (arg == "--raw")
            opts.raw = utf8Path(value());
        else if (arg == "--sequence")
            opts.sequence = utf8Path(value());
        else if (arg == "--hz")
            opts.hz = number();
        else if (arg == "--orbit")
            opts.orbit = true;
        else if (arg == "--no-detail")
            opts.detail = false;
        else if (arg == "--no-city")
            opts.city = false;
        else if (arg == "--no-trees")
            opts.trees = false;
        else if (arg == "--no-traffic")
            opts.traffic = false;
        else if (arg == "--no-shadows")
            opts.shadows = false;
        else if (arg == "--no-cull")
            opts.cull = false;
        else if (arg == "--view")
            opts.view = count(true);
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
            if (std::abs(lat) > 90 || std::abs(lon) > 180 || alt > maxAltitude || alt < -1000.)
                throw std::runtime_error(
                    "Expected latitude -90..90, longitude -180..180 and altitude -1000..44000000 m");
            custom.eye = position(lat, lon, alt);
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
    if ((opts.fov && (*opts.fov < 20 || *opts.fov > 100)) || opts.view > lastView ||
        !std::isfinite(opts.exposure) || opts.exposure <= 0 ||
        (opts.hour && (*opts.hour < 0 || *opts.hour > 24)))
        throw std::runtime_error("Option out of range, see --help");
    if (opts.hz < 1 || opts.hz > 240 || ((!opts.sequence.empty() || !opts.raw.empty()) && opts.frames <= 0))
        throw std::runtime_error("Use --sequence DIR --frames N and --hz 1..240");
    if (int(!opts.sequence.empty()) + int(!opts.still.empty()) + int(!opts.raw.empty()) +
            int(opts.bench != 0) >
        1)
        throw std::runtime_error("Pick one of --still, --bench, --raw or --sequence");
    if (!opts.trace.empty() && !opts.bench)
        throw std::runtime_error("Use --trace FILE.csv with --bench N");
    if (!opts.poses.empty()) {
        if (!opts.headless() || opts.bench)
            throw std::runtime_error("Use --poses FILE.csv with --still, --raw or --sequence");
        const auto media = !opts.still.empty() ? opts.still : !opts.raw.empty() ? opts.raw : opts.sequence;
        const auto pose = fs::weakly_canonical(fs::absolute(opts.poses));
        const auto target = fs::weakly_canonical(fs::absolute(media));
        if (pose == target || (fs::exists(pose) && fs::exists(target) && fs::equivalent(pose, target)) ||
            (!opts.sequence.empty() && pose.parent_path() == target &&
             pose.filename().u8string().starts_with(u8"frame-") && pose.extension() == ".png"))
            throw std::runtime_error("Use a separate file for camera poses");
    }
    if (opts.place && (opts.camera || opts.place->empty()))
        throw std::runtime_error("Supply a name for --place or coordinates for --at");
    if (opts.source == Options::Source::Auto)
        opts.source = opts.headless() ? Options::Source::Offline : Options::Source::Live;
    if (opts.wait < 0)
        opts.wait = opts.headless() && !opts.bench ? 2. : 0.;
    if (opts.wait > 0. && !opts.headless())
        throw std::runtime_error("--wait-tiles is for offscreen capture or benchmark");
    return opts;
}

// Pixel coordinates are measured from the upper left edge. Export the nominal
// pinhole camera, independent of the subpixel pattern used for antialiasing.
void recordPose(std::ostream& csv, int frame, const Flight& flight, Geo geo, Size size, float exposure) {
    const auto& cam = flight.cam;
    const double focal = .5 * size.height / std::tan(.5 * cam.fov);
    csv << frame << ',' << flight.worldTime << ',' << geo.lat << ',' << geo.lon << ',' << geo.alt << ','
        << size.width << ',' << size.height << ',' << focal << ',' << focal << ',' << .5 * size.width << ','
        << .5 * size.height;
    for (Vec3 axis : {cam.eye, cam.right(), cam.up() * -1., cam.forward(), sunlight(flight.hour)})
        csv << ',' << axis.x << ',' << axis.y << ',' << axis.z;
    csv << ',' << exposure << '\n';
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
    const auto planet = loadHeights(o.data, "planet");
    std::vector<uint16_t> heights, detail, bay;
    if (o.alps && fs::exists(o.data / "alps.h16.bin"))
        heights = loadHeights(o.data, "alps");
    if (!heights.empty() && o.detail && fs::exists(o.data / "swiss.h16.bin") &&
        (fs::exists(o.data / "swiss.rgba.bin") || fs::exists(o.data / "swiss.bc7.bin"))) {
        detail = loadHeights(o.data, "swiss");
        std::puts("Swiss inset: 6 m");
    }
    std::unique_ptr<TileSet> tiles;
    if (o.source != Options::Source::Base)
        tiles = std::make_unique<TileSet>(o.cache, o.source == Options::Source::Live, o.data / "starter",
                                          uint64_t(o.diskMiB) << 20);
    if (o.city && fs::exists(o.data / "bay.h16.bin"))
        bay = loadHeights(o.data, "bay");
    Terrain terrain{heights, detail, planet, tiles.get(), bay};
    Gpu gpu(window, window ? drawable(window) : o.size, terrain, o.data, o.shaders, o.vsync, o.validation,
            o.msaa, o.traffic, o.trees, o.orbit);
    terrain.objects = gpu.objectLayer();
    int initial = o.view >= 0 ? o.view : (!bay.empty() && !o.camera && !o.place ? 0 : 5);
    Flight flight(terrain, initial, o.seconds);
    Finder finder{Places(o.data)};
    flight.debug = o.debug;
    flight.showHud = o.showHud;
    flight.help = o.help;
    flight.clouds = o.clouds;
    if (o.camera) {
        flight.cam = *o.camera;
        flight.cam.constrain(terrain);
        flight.globe.reset();
        flight.autoplay = false;
    }
    if (o.place) {
        finder.places.edit(*o.place);
        const auto* match = finder.places.current();
        if (!match || finder.places.text().find_first_not_of(' ') == std::string::npos)
            throw std::runtime_error("No place found. Try a city or latitude, longitude.");
        finder.destination = *match;
        auto g = match->target;
        std::printf("Place: %s, %s\n", match->name.c_str(), match->region.c_str());
        flight.cam.eye = position(g.lat, g.lon, g.alt);
        flight.cam.fov = 50. * rad;
        flight.overhead();
    }
    if (o.paused) {
        flight.autoplay = false;
        flight.paused = true;
    }
    if (o.hour || o.camera || o.place)
        flight.setLocalTime(o.hour.value_or(14.5));
    if (o.fov)
        flight.zoom(*o.fov);
    if (o.orbit)
        flight.toggleOrbit();
    if (flight.orbit && flight.orbit->object) {
        auto& hit = *flight.orbit->object;
        auto g = geographic(flight.orbit->focus);
        std::printf("Focus: %.*s | lat %.7f lon %.7f | %.2f m MSL", int(hit.name.size()), hit.name.data(),
                    g.lat, g.lon, g.alt);
        if (hit.feature)
            std::printf(" | feature %016llx", static_cast<unsigned long long>(hit.feature));
        std::puts("");
    }
    auto where = geographic(flight.cam.eye);
    std::printf("Ready in %.0f ms | view %d | lat %.6f lon %.6f | %.0f m MSL | %s\n",
                ms(Clock::now() - start), flight.view, where.lat, where.lon, where.alt,
                tiles ? (o.source == Options::Source::Live ? "streaming" : "offline cache") : "base maps");
    std::fflush(stdout);
    Metrics metrics;
    std::vector<double> frameMs, cpuMs, gpuMs;
    struct Observation {
        double second;
        Geo eye;
        size_t patches;
        int uploads, resident;
    };
    std::vector<Observation> trace;
    if (!o.trace.empty()) {
        if (!o.trace.parent_path().empty())
            fs::create_directories(o.trace.parent_path());
        trace.reserve(o.bench);
    }
    int frame = 0;
    const int warmup = o.bench ? 24 : 0;
    const int end = o.bench ? warmup + o.bench : o.frames ? o.frames : window ? 0 : 1;
    auto last = Clock::now(), sampleStart = last;
    fs::path shot;
    const bool sequence = !o.sequence.empty() || !o.raw.empty();
    std::ofstream poses;
    if (!o.poses.empty()) {
        if (!o.poses.parent_path().empty())
            fs::create_directories(o.poses.parent_path());
        poses.open(o.poses);
        if (!poses)
            throw std::runtime_error("Cannot open camera pose output");
        poses << "frame,world_s,lat_deg,lon_deg,alt_m,width_px,height_px,fx_px,fy_px,cx_px,cy_px,"
                 "eye_x_m,eye_y_m,eye_z_m,right_x,right_y,right_z,down_x,down_y,down_z,"
                 "forward_x,forward_y,forward_z,sun_x,sun_y,sun_z,exposure\n"
              << std::setprecision(17);
    }
    std::ofstream raw;
    if (!o.raw.empty()) {
        if (!o.raw.parent_path().empty())
            fs::create_directories(o.raw.parent_path());
        raw.open(o.raw, std::ios::binary);
        if (!raw)
            throw std::runtime_error("Cannot open BGRA output");
    }
    int presented = 0;
    uint64_t triangles = 0;
    auto updateStart = last;
    const auto preloadStart = Clock::now();
    bool preload = tiles && o.wait > 0.;
    bool offlinePlace = o.place.has_value() && o.source != Options::Source::Live && !o.orbit;
    while (!end || frame < end) {
        if (!preload && frame == warmup) {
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
            if (!poll(window, flight, gpu, shot, o.captures, finder))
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
        if (dt > 0 && !preload && !finder.open)
            flight.tick(dt, movement, boost);
        if (!window && !o.bench && dt == 0 && flight.autoplay)
            flight.speedReadout = length(tour(flight.view, flight.time + .001).eye - flight.cam.eye) * 1000;
        auto [w, h] = gpu.size();
        TileStatus stream;
        if (tiles) {
            tiles->tick(flight.tileCamera(), w, h, !heights.empty(), dt, preload);
            stream = tiles->stats();
            flight.cam.constrain(terrain);
        }
        if (o.source != Options::Source::Live && !stream.io.queued && !stream.io.active && !stream.io.ready) {
            auto overview = [&](Vec3 eye) {
                auto p = bayChart(geographic(eye));
                if (!bay.empty() && std::max(std::abs(p.x), std::abs(p.z)) < 10000.)
                    return p.y;
                return overviewAltitude(geographic(eye), !heights.empty(), tiles.get());
            };
            if (flight.journey)
                flight.limitArrival(overview(flight.journey->finish.eye));
            if (offlinePlace && flight.globe && !flight.globe->anchor && !flight.journey) {
                auto height = overview(flight.cam.eye);
                if (height > flight.globe->altitude + 1.) {
                    flight.cam.eye = unit(flight.cam.eye) * (radius + height);
                    flight.overhead();
                    std::printf("Local tiles unavailable, centred a regional overview at %.0f km\n",
                                height * .001);
                }
            }
            offlinePlace = false;
        }
        if (tiles) {
            if (preload) {
                if ((stream.io.queued + stream.io.active + stream.io.ready == 0 && !stream.uploads) ||
                    ms(Clock::now() - preloadStart) >= o.wait * 1000.) {
                    preload = false;
                    gpu.restartHistory();
                    continue;
                }
                if (!stream.uploads) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                    continue;
                }
            }
        }
        const auto& cam = flight.cam;
        auto uniforms = frameOf(cam, w, h, flight.worldTime, flight.hour, o.exposure, flight.debug);
        if (!detail.empty())
            uniforms.eye.w = detailExtent;
        uniforms.grid.w = heights.empty() ? 0.f : 1.f;
        uniforms.bay.w = bay.empty() ? 0.f : 1.f;
        uniforms.shadow.w = o.shadows ? 1.f : 0.f;
        if (!o.trees)
            uniforms.surfaceOrigin.w = -1.f;
        uniforms.stream.y = float(stream.resident);
        uniforms.stream.w = flight.clouds ? 1.f : 0.f;
        auto patches = visiblePatches(uniforms, o.cull);
        // The FPS indicator measures presentations only. Still captures have no display refresh.
        auto geo = geographic(cam.eye);
        if (finder.destination && !flight.journey) {
            auto at = finder.destination->target;
            if (!flight.globe || std::abs(geo.lat - at.lat) > .0001 || std::abs(geo.lon - at.lon) > .0001 ||
                flight.globe->anchor)
                finder.destination.reset();
        }
        HudStats stats{
            .width = w,
            .height = h,
            .latitude = geo.lat,
            .longitude = geo.lon,
            .altitudeM = geo.alt,
            .speedMps = flight.speedReadout,
            .headingDeg = cam.yaw / rad,
            .fps = metrics.fps,
            .cpuMs = metrics.cpu,
            .gpuMs = metrics.gpu,
            .triangles = patches.size() * patchSide * patchSide * 2 + gpu.objects().triangles,
            .memoryMiB = gpu.memoryMiB(),
            .autoplay = flight.autoplay,
            .paused = flight.paused,
            .tourSeconds = flight.time,
            .help = flight.help,
            .creditsOnly = !flight.showHud && !finder.open,
            .swiss = !detail.empty() && geo.alt < 420000 && std::abs(geo.lat - centerLat) < 7 &&
                     std::abs(geo.lon - centerLon) < 9,
            .bay = !bay.empty() && geo.alt < 420000. && std::abs(geo.lat - bayLat) < 3. &&
                   std::abs(geo.lon - bayLon) < 4.,
            .forest = o.trees && uniforms.site.w > 0 && geo.alt < 12000.,
            .orbit = flight.orbit.has_value(),
            .target = flight.orbit && flight.orbit->object ? flight.orbit->object->name : std::string_view{},
            .targetM = flight.orbit && flight.orbit->object ? geographic(flight.orbit->focus).alt : 0.,
            .globe = flight.globe.has_value(),
            .streaming = bool(tiles),
            .online = stream.online,
            .view = flight.view,
            .debug = flight.debug,
            .resident = stream.resident,
            .wanted = stream.wanted,
            .matched = stream.matched,
            .zoom = stream.zoom,
            .queued = stream.io.queued + stream.io.active + stream.io.ready,
            .localHour = flight.localTime(),
            .uploads = stream.uploads,
            .failures = stream.io.failures,
            .clouds = flight.clouds,
            .search = finder.open ? &finder.places : nullptr,
            .traveling = flight.journey.has_value(),
            .destination = finder.destination ? &*finder.destination : nullptr};
        auto vertices = makeHud(stats);
        if (!preload && !window && frame + 1 == end)
            shot = o.still;
        if (!preload && !o.sequence.empty()) {
            char name[48];
            std::snprintf(name, sizeof(name), "frame-%06d.png", frame);
            shot = o.sequence / name;
        }
        // Independent PNGs resolve the complete subpixel pattern at one
        // recorded camera pose. A seek and the corresponding sequence frame
        // must use identical inputs regardless of previous camera motion.
        if (!preload && !window && !shot.empty() && !o.msaa) {
            gpu.restartHistory();
            for (int k = 0; k < 7; ++k) {
                gpu.draw(uniforms, patches, {}, {}, tiles.get());
                if (tiles)
                    tiles->submitted();
            }
        }
        auto t = gpu.draw(uniforms, patches, vertices, shot, tiles.get(),
                          (!preload && raw.is_open()) ? &raw : nullptr);
        if (!t.drawn)
            continue;
        if (tiles)
            tiles->submitted();
        if (preload)
            continue;
        const bool saved = !shot.empty() || raw.is_open();
        if (saved && poses.is_open())
            recordPose(poses, sequence ? frame : 0, flight, geo, {w, h}, o.exposure);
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
        if ((o.bench || (window && o.frames)) && frame >= warmup) {
            triangles += patches.size() * patchSide * patchSide * 2;
            if (!o.trace.empty())
                trace.push_back({flight.time, geo, patches.size(), stream.uploads, stream.resident});
            frameMs.push_back(wall);
            cpuMs.push_back(work);
            if (t.gpuMs > 0)
                gpuMs.push_back(t.gpuMs);
        }
        ++frame;
    }
    auto remaining = gpu.idle();
    if (poses.is_open()) {
        poses.close();
        if (!poses)
            throw std::runtime_error("Could not write camera poses");
    }
    const double elapsed = ms(Clock::now() - sampleStart);
    auto scene = gpu.objects();
    if (scene.triangles)
        std::printf("Objects: %u buildings (%u detailed), %u trees, %u cars, %u boats, %u casters, %u "
                    "triangles, %u overflows\n",
                    scene.buildings, scene.full, scene.trees, scene.cars, scene.boats, scene.casters,
                    scene.triangles, scene.overflows);
    auto peak = gpu.peaks();
    if ((o.bench || o.frames > 1) && peak.triangles)
        std::printf("Peak objects: %u buildings, %u trees, %u cars, %u boats, %u casters, %u triangles | %u "
                    "total overflows\n",
                    peak.buildings, peak.trees, peak.cars, peak.boats, peak.casters, peak.triangles,
                    peak.overflows);
    if (o.validation && peak.overflows)
        throw std::runtime_error("Truncated GPU instance list");
    if (tiles) {
        auto s = tiles->stats();
        std::printf("Tiles: %d/%d requested resident | %d/%d slots | %llu loaded, %llu evicted | %llu "
                    "cached, %llu downloads, %llu bytes, %llu failures\n",
                    s.matched, s.wanted, s.resident, capacity, (unsigned long long)s.loaded,
                    (unsigned long long)s.evictions, (unsigned long long)s.io.hits,
                    (unsigned long long)s.io.downloads, (unsigned long long)s.io.bytes,
                    (unsigned long long)s.io.failures);
    }
    if (o.bench) {
        gpuMs.insert(gpuMs.end(), remaining.begin(), remaining.end());
        if (!o.trace.empty()) {
            // Query results arrive in submission order after the two frames
            // in flight. Join them after draining the queue, outside timing.
            std::ofstream csv(o.trace);
            bool timed = gpuMs.size() == trace.size();
            csv << "frame,route_s,lat,lon,alt_m,patches,uploads,resident,cpu_ms,host_ms,gpu_ms\n";
            csv << std::setprecision(12);
            for (size_t i = 0; i < trace.size(); i++) {
                const auto& f = trace[i];
                csv << i << ',' << f.second << ',' << f.eye.lat << ',' << f.eye.lon << ',' << f.eye.alt << ','
                    << f.patches << ',' << f.uploads << ',' << f.resident << ',' << cpuMs[i] << ','
                    << frameMs[i] << ',';
                if (timed)
                    csv << gpuMs[i];
                csv << '\n';
            }
            if (!csv.flush())
                throw std::runtime_error("Could not write " + o.trace.string());
        }
        std::printf("Average submitted terrain triangles: %.0f\n", double(triangles) / o.bench);
        std::printf("Offscreen, %d frames, %ux%u: %.1f fps | CPU p50 %.3f ms | GPU p50 %.3f ms p99 %.3f ms | "
                    "host p99 %.3f ms\n",
                    o.bench, o.size.width, o.size.height, 1000. * o.bench / elapsed, percentile(cpuMs, .5),
                    percentile(gpuMs, .5), percentile(gpuMs, .99), percentile(frameMs, .99));
    } else if (window) {
        std::printf("%d window frames in %.2f s, %.1f fps", frame, elapsed * .001, 1000. * frame / elapsed);
        if (o.frames && !cpuMs.empty()) {
            gpuMs.insert(gpuMs.end(), remaining.begin(), remaining.end());
            std::printf(" | CPU p50 %.3f ms | GPU p50 %.3f ms p99 %.3f ms | host p99 %.3f ms",
                        percentile(cpuMs, .5), percentile(gpuMs, .5), percentile(gpuMs, .99),
                        percentile(frameMs, .99));
        } else if (metrics.gpu > 0)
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
            SDL_CreateWindow("Frog Engine  /  Earth", options.size.width, options.size.height, flags),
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
