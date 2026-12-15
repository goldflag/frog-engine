#include "input.hpp"
#include "camera_list.hpp"
#include "coast.hpp"
#include "airfields.hpp"
#include "observations.hpp"
#include "city_stream.hpp"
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
    fs::path cache = cachePath(), trace, poses, cameraList;
    std::vector<CameraInput> cameras;
    enum class Source { Auto, Base, Offline, Live } source = Source::Auto;
    double hz = 30, wait = -1;
    int diskMiB = 1024, msaa = 0, samples = 0;
    bool alps = true, clouds = true, city = true, trees = true, shadows = true, traffic = true;
    bool vectors = true, waves = true;
    std::optional<Weather> weather;
    std::optional<Wind> wind;
    bool observations{}, liveNetwork{}, lightning=true;
    fs::path weatherFile;
    int view = -1, frames = 0, bench = 0, debug = 0;
    double seconds = 0;
    std::optional<double> fov;
    std::optional<double> hour;
    std::optional<SolarTrack> track;
    bool utc{};
    bool listChapters=false;
    bool fixedExposure = false;
    float exposure = 1;
    bool showHud = true, help = false, vsync = true, validation = false, retina = false, paused = false;
    std::optional<Camera> camera;
    std::optional<double> agl;
    std::optional<std::string> place;
    bool headless() const { return bench || !still.empty() || !sequence.empty() || !raw.empty(); }
};
void usage() {
    std::puts(
        "Frog Engine | Earth\n"
        "  ./run.sh [--view 0..16] [--chapters] [--hour 0..24] [--size 1440x900] [--retina] [--no-vsync]\n"
        "           [--date YYYY-MM-DD | --utc YYYY-MM-DDTHH:MM:SSZ]\n"
        "           [--time SECONDS] [--fov DEGREES] [--exposure SCALE] [--fixed-exposure] [--orbit] [--paused] [--clean] "
        "[--help-panel]\n"
        "           [--at LAT LON MSL HEADING PITCH | --ground LAT LON AGL HEADING PITCH | --place NAME]\n"
        "           [--lod|--bare] [--validation]\n"
        "           [--still PATH.png] [--bench FRAMES [--trace FILE.csv]] [--frames N] [--data DIRECTORY] "
        "[--shaders DIRECTORY]\n"
        "           [--sequence DIR|--raw FILE.bgra  --frames N --hz 30] [--poses FILE.csv]\n"
        "           [--sequence DIR --cameras FILE.csv] [--samples 1..128]\n"
        "           [--no-detail] [--no-cull] [--no-vectors]\n"
        "           [--weather clear|fair|broken|overcast|rain|storm|fog|snow|cumulus|front|showers|live | --weather-file CSV[.gz]] [--wind FROM_DEG MPS] [--no-lightning]\n"
        "           [--stream|--offline|--no-stream] [--cache DIR] [--disk-mib N] [--wait-tiles SEC]\n"
        "           [--pages] [--no-alps] [--no-clouds] [--no-waves] [--no-city] [--no-trees] [--no-shadows] "
        "[--no-traffic] [--msaa 1|2|4|8]\n"
        "Views 0 San Francisco, 5 globe, 6 descent, 7 Milan flight, 8 night lights, 9 Mount Fuji. Views 1-4 "
        "Swiss Alps.\n"
        "10 Manhattan, 11 London, 12 Paris, 13 Tokyo, 14 Alps to Milan, 15 world tour, 16 Na Pali Coast.\n"
        "The window opens on Earth. Drag to move, scroll to zoom, Shift + drag to tilt. Right-click for a point.\n"
        "F searches. J plays the world tour. H opens help. I shows performance. "
        "Open Time & weather to adjust the sun, clouds, wind and sea.\n"
        "Use --still or --bench for an offscreen Vulkan run.");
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
            opts.listChapters=true;
            continue;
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
        else if (arg == "--samples") {
            opts.samples = count();
            if (opts.samples > 128)
                throw std::runtime_error("Use --samples 1 through 128");
        } else if (arg == "--msaa") {
            opts.msaa = count();
            if (opts.msaa != 1 && opts.msaa != 2 && opts.msaa != 4 && opts.msaa != 8)
                throw std::runtime_error("MSAA must be 1, 2, 4 or 8");
        } else if (arg == "--disk-mib")
            opts.diskMiB = count(true);
        else if (arg == "--wait-tiles") {
            opts.wait = number();
            if (opts.wait < 0 || opts.wait > 600.)
                throw std::runtime_error("Use --wait-tiles 0 through 600 seconds");
        } else if (arg == "--wind") {
            double bearing=number();
            opts.wind=Wind::from(bearing,number());
        } else if (arg == "--weather") {
            auto requested = value();
            if(!opts.weatherFile.empty())throw std::runtime_error("Choose weather by name or from a file");
            opts.weather.reset();
            opts.observations=requested=="live";
            for (int i=0;i<int(Weather::Count);++i)
                if(weatherName(Weather(i))==requested) opts.weather=Weather(i);
            if(!opts.weather && !opts.observations) throw std::runtime_error("Use --weather clear, fair, broken, overcast, rain, storm, fog, snow, cumulus, front, showers or live");
        } else if (arg=="--weather-file") {
            if(opts.observations || opts.weather)throw std::runtime_error("Choose weather by name or from a file");
            opts.weatherFile=utf8Path(value());
            if(opts.weatherFile.empty())throw std::runtime_error("Expected a METAR CSV or CSV.gz file");
            opts.observations=true;
        } else if(arg=="--no-lightning")
            opts.lightning=false;
        else if (arg == "--no-vectors")
            opts.vectors=false;
        else if (arg == "--no-waves")
            opts.waves = false;
        else if (arg == "--no-clouds")
            opts.clouds = false;
        else if (arg == "--pages")
            opts.debug = 3;
        else if (arg == "--no-alps")
            opts.alps = false;
        else if (arg == "--trace")
            opts.trace = utf8Path(value());
        else if (arg == "--poses")
            opts.poses = utf8Path(value());
        else if (arg == "--cameras")
            opts.cameraList = utf8Path(value());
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
        else if (arg == "--date" || arg == "--utc") {
            if (opts.track)
                throw std::runtime_error("Specify just one --date or --utc");
            opts.utc = arg == "--utc";
            opts.track = opts.utc ? utcInstant(value()) : calendarDate(value());
        } else if (arg == "--fixed-exposure")
            opts.fixedExposure=true;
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
        else if (arg == "--at" || arg == "--ground") {
            if (opts.camera)
                throw std::runtime_error("Specify a single camera");
            Camera custom;
            const double lat = number(), lon = number(), alt = number();
            if (std::abs(lat) > 90 || std::abs(lon) > 180 || alt > maxAltitude || alt < -1000.)
                throw std::runtime_error(
                    "Expected latitude -90..90, longitude -180..180 and altitude -1000..44000000 m");
            if (arg == "--ground") {
                if (alt < .8 || alt > 1000.)
                    throw std::runtime_error("Expected height above terrain from 0.8 to 1000 m");
                opts.agl = alt;
            }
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
    if ((opts.fov && (*opts.fov < 6 || *opts.fov > 100)) || opts.view > lastView ||
        !std::isfinite(opts.exposure) || opts.exposure <= 0 ||
        (opts.hour && (*opts.hour < 0 || *opts.hour > 24)))
        throw std::runtime_error("Option out of range, see --help");
    if (opts.utc && (opts.hour || !opts.cameraList.empty()))
        throw std::runtime_error("--utc supplies the solar hour and cannot be combined with --hour or --cameras");
    if(opts.listChapters) {
        for (const auto& c:chapters(opts.view<0 ? 0:opts.view))
            std::printf("%.0f\t%s\n",c.second,c.name);
        std::exit(0);
    }
    if (!opts.cameraList.empty()) {
        if (opts.sequence.empty() || opts.frames || opts.view>=0 || opts.camera || opts.place || opts.orbit ||
            opts.fov || opts.hour || opts.weather || opts.observations || opts.seconds!=0.)
            throw std::runtime_error("Use --cameras FILE.csv with --sequence DIR. Each row provides a camera, time and weather.");
        std::ifstream input(opts.cameraList);
        if (!input)
            throw std::runtime_error("Cannot open camera list");
        opts.cameras = readCameras(input);
        if (opts.wind && opts.cameras.front().wind)
            throw std::runtime_error("Choose --wind or wind columns in the camera list");
        if (opts.track && opts.cameras.front().track)
            throw std::runtime_error("Use either --date or the date column in the camera list");
        opts.frames = int(opts.cameras.size());
        opts.view=5;
        if ((!opts.poses.empty() && fs::exists(opts.poses) && fs::equivalent(opts.poses,opts.cameraList)) ||
            (fs::exists(opts.sequence) && fs::equivalent(opts.sequence,opts.cameraList.parent_path().empty() ? fs::path(".") : opts.cameraList.parent_path()) &&
             opts.cameraList.filename().string().starts_with("frame-") && opts.cameraList.extension()==".png"))
            throw std::runtime_error("Keep camera input and outputs separate");
    }
    if (opts.hz < 1 || opts.hz > 240 || ((!opts.sequence.empty() || !opts.raw.empty()) && opts.frames <= 0))
        throw std::runtime_error("Use --sequence DIR --frames N and --hz 1..240");
    if (int(!opts.sequence.empty()) + int(!opts.still.empty()) + int(!opts.raw.empty()) +
            int(opts.bench != 0) >
        1)
        throw std::runtime_error("Pick one of --still, --bench, --raw or --sequence");
    if (opts.samples && (opts.msaa || !opts.headless() || opts.bench))
        throw std::runtime_error("Use --samples with --still, --raw or --sequence and omit --msaa");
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
    if (opts.agl && opts.orbit)
        throw std::runtime_error("Use --ground for terrain following or --orbit for point tracking");
    if (opts.place && (opts.camera || opts.place->empty()))
        throw std::runtime_error("Supply a name for --place or coordinates for --at");
    // An explicit live request may fetch station data for a capture.
    // --offline and --no-stream always suppress network access.
    opts.liveNetwork=opts.source==Options::Source::Auto || opts.source==Options::Source::Live;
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
void recordPose(std::ostream& csv, int frame, const Flight& flight, Geo geo, Size size, float exposure, const Frame& f, const Observation* report, const SolarTrack* track) {
    const auto& cam = flight.cam;
    Vec3 moon = tangent(geo).world({f.moon.x, f.moon.y, f.moon.z});
    const double focal = .5 * size.height / std::tan(.5 * cam.fov);
    csv << frame << ',' << flight.worldTime << ',' << geo.lat << ',' << geo.lon << ',' << geo.alt << ','
        << size.width << ',' << size.height << ',' << focal << ',' << focal << ',' << .5 * size.width << ','
        << .5 * size.height;
    for (Vec3 axis : {cam.eye, cam.right(), cam.up() * -1., cam.forward(), track ? track->direction(flight.hour) : sunlight(flight.hour)})
        csv << ',' << axis.x << ',' << axis.y << ',' << axis.z;
    csv << ',' << exposure << ',' << flight.clouds << ',' << f.weather.x << ',' << f.weather.y << ',' << f.weather.z << ',' << f.weather.w << ',' << f.wind.x << ',' << f.wind.y << ',' << f.wind.z << ',' << f.advection.x << ',' << f.advection.y
        << ',' << f.advection.z << ',' << f.advection.w
        << ',' << (report?report->time.time_since_epoch().count():0)
        << ',' << (report?report->at.lat:0.) << ',' << (report?report->at.lon:0.)
        << ',' << (report?report->temperature.value_or(-999.f):-999.f)
        << ',' << (report?report->gust:0.f)
        << ',' << f.lightning.x << ',' << f.lightning.y << ',' << f.lightning.z << ',' << f.lightning.w << ',' << f.metering.x
        << ',' << f.scud.x << ',' << f.scud.y << ',' << f.scud.z << ',' << f.scud.w
        << ',' << (track ? track->epoch+2451545. : 0.) << ',' << (track ? track->distance : 1.) << ',' << int(f.metering.z)
        << ',' << moon.x << ',' << moon.y << ',' << moon.z << ',' << 2. * f.moon.w / rad << ',' << f.moonPrime.w << '\n';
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
    std::unique_ptr<WeatherFeed> observations;
    auto enableWeather=[&] {
        if(!observations)observations=std::make_unique<WeatherFeed>(o.cache,o.weatherFile,o.liveNetwork);
    };
    if(o.observations)enableWeather();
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
    std::unique_ptr<CityStream> cities;
    const bool vectors = o.city && o.vectors && o.source!=Options::Source::Base;
    const uint64_t budget = uint64_t(o.diskMiB) << 20;
    const uint64_t vectorBudget = vectors ? budget/4 : 0;
    if (o.source != Options::Source::Base)
        tiles = std::make_unique<TileSet>(o.cache, o.source == Options::Source::Live, o.data / "starter",
                                          budget-vectorBudget);
    if (o.city && fs::exists(o.data / "bay.h16.bin"))
        bay = loadHeights(o.data, "bay");
    auto coast = coastalMap(o.data, bay);
    auto survey = bay.empty() ? std::vector<uint16_t>{} : coastalSurvey(o.data);
    Terrain terrain{heights, detail, planet, tiles.get(), bay};
    terrain.coast = coast;
    terrain.survey = survey;
    Airfields airfields;
    if(vectors && airfields.load(o.data / "runways.bin")) {
        terrain.airfields=&airfields;
        std::printf("Airfields: %zu paved runways\n",airfields.size());
    }
    if (vectors)
        cities = std::make_unique<CityStream>(o.cache / "vectors-v1", o.source==Options::Source::Live,
            o.data / "vectors", vectorBudget, terrain,
            o.trees && (fs::exists(o.data / "foliage.bc7.bin") || fs::exists(o.data / "foliage.rgba.bin")));
    if (window) {
        SDL_SetWindowTitle(window, "Frog Engine  /  Preparing graphics...");
        SDL_PumpEvents();
    }
    Gpu gpu(window, window ? drawable(window) : o.size, terrain, o.data, o.shaders, o.vsync, o.validation,
            o.msaa, o.traffic, o.trees, o.orbit, cities.get());
    terrain.objects = gpu.objectLayer();
    if (cities) {
        cities->attach(terrain.objects);
        terrain.objects = cities.get();
    }
    const bool oceanColour = fs::is_regular_file(o.data / "ocean.bc7.bin");
    const bool hasWorld = cities && fs::exists(o.data / "vectors/14");
    // Interactive sessions start on the map. Keep the existing default scene for
    // unattended captures and benchmarks, including --time without --view.
    const int captureView = hasWorld ? worldView : !bay.empty() ? 0 : 5;
    const int initial = o.view >= 0 ? o.view : (window || o.camera || o.place) ? 5 : captureView;
    Flight flight(terrain, initial, o.seconds);
    Explorer ui(o.data);
    Input controls(window, flight, ui);
    ui.hint = window && o.view < 0 && !o.camera && !o.place;
    ui.panel = o.help ? Panel::Help : Panel::None;
    ui.env.waves = o.waves;
    ui.env.lightning = o.lightning;
    ui.env.changedTime = o.hour.has_value() || o.utc;
    ui.env.date = o.track;
    if (o.wind)
        ui.env.setWind(*o.wind);
    flight.debug = o.debug;
    flight.showHud = o.showHud;
    flight.clouds = o.clouds;
    flight.observations=o.observations;
    if(o.weather)flight.setWeather(*o.weather);
    if (o.camera) {
        flight.cam = *o.camera;
        if (o.agl) {
            flight.walk(*o.agl);
            flight.cam.pitch = std::clamp(o.camera->pitch, -90. * rad, 90. * rad);
        } else
            flight.cam.constrain(terrain);
        flight.globe.reset();
        flight.autoplay = false;
    }
    if (o.place) {
        ui.places.edit(*o.place);
        const auto* match = ui.places.current();
        if (!match || ui.places.text().find_first_not_of(' ') == std::string::npos)
            throw std::runtime_error("No place found. Try a city or latitude, longitude.");
        ui.destination = *match;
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
    const SolarTrack* track = o.track ? &*o.track : nullptr;
    if (o.utc) {
        flight.scriptedClock = false;
        flight.hour = track->referenceHour;
    } else if (o.hour || o.camera || o.place)
        flight.setLocalTime(o.hour.value_or(14.5));
    if (o.fov)
        flight.zoom(*o.fov);
    auto beginOrbit = [&] {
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
    };
    const bool deferOrbit = o.orbit && tiles && o.wait > 0.;
    if (o.orbit && !deferOrbit)
        beginOrbit();
    auto logReady = [&] {
        if (window) {
            SDL_SetWindowTitle(window, "Frog Engine  /  Earth");
            SDL_SetWindowProgressState(window, SDL_PROGRESS_STATE_NONE);
        }
        auto where = geographic(flight.cam.eye);
        std::printf("Ready in %.0f ms | view %d | lat %.6f lon %.6f | %.0f m MSL | %s\n",
                    ms(Clock::now() - start), flight.view, where.lat, where.lon, where.alt,
                    tiles ? (o.source == Options::Source::Live ? "streaming" : "offline cache")
                          : "base maps");
        std::fflush(stdout);
    };
    if (!(tiles && o.wait > 0.))
        logReady();
    Metrics metrics;
    std::vector<double> frameMs, cpuMs, gpuMs;
    struct TraceSample {
        double second;
        Geo eye;
        size_t patches;
        int uploads, resident;
    };
    std::vector<TraceSample> trace;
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
                 "forward_x,forward_y,forward_z,sun_x,sun_y,sun_z,exposure,clouds,cloud_cover,cloud_base_m,cloud_depth_m,fog_per_km,wind_east_mps,wind_south_mps,rain,drift_east_m,drift_south_m,snow,thunder,observation_unix_s,station_lat_deg,station_lon_deg,temperature_c,wind_gust_mps,bolt_east_m,bolt_msl_m,bolt_south_m,bolt_power,fixed_exposure,low_cover,low_base_m,low_depth_m,low_extinction_scale,solar_jd,solar_au,frozen_samples,moon_x,moon_y,moon_z,moon_diameter_deg,moon_lit_fraction\n"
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
    auto preloadStart = Clock::now();
    bool preload = tiles && o.wait > 0.;
    bool offlinePlace = o.place.has_value() && o.source != Options::Source::Live && !o.orbit;
    int requested = -1;
    while (!end || frame < end) {
        if (!o.cameras.empty() && requested != frame) {
            const auto& input=o.cameras.at(frame);
            flight.preset(5,input.seconds);
            flight.globe.reset();
            flight.cam=input.camera;
            flight.groundHeight=input.groundHeight;
            flight.followTerrain();
            flight.setLocalTime(input.hour);
            if (input.track)
                track = &*input.track;
            flight.setWeather(input.weather);
            preloadStart=Clock::now();
            preload=tiles && o.wait>0.;
            requested=frame;
        }
        if (!preload && frame == warmup) {
            gpu.idle();
            sampleStart = Clock::now();
            last = sampleStart;
        }
        const auto begin = Clock::now();
        auto delta = ms(begin - last);
        last = begin;
        if (window) {
            if (!controls.poll(gpu, shot, o.captures))
                break;
            if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) {
                SDL_Delay(50);
                continue;
            }
        }
        double dt = window ? std::min(.05, delta * .001) : o.bench && frame >= warmup ? 1. / 60. : 0;
        if (sequence && frame > 0 && o.cameras.empty())
            dt = 1. / o.hz;
        if (window)
            track = ui.env.date ? &*ui.env.date : nullptr;
        if (dt > 0 && !preload) {
            if (window)
                controls.advance(dt);
            else
                flight.tick(dt, {}, false);
        }
        if (!window && !o.bench && dt == 0 && flight.autoplay)
            flight.speedReadout = length(tour(flight.view, flight.time + .001).eye - flight.cam.eye) * 1000;
        auto [w, h] = gpu.size();
        auto requestCamera=flight.tileCamera();
        if((flight.autoplay || flight.paused) && flight.view>=firstCityView && !flight.journey){
            auto shot=worldFlight(flight.view,flight.time);
            if(shot.prefetch) requestCamera=*shot.prefetch;
        }
        CityStatus city;
        if(cities) {
            auto sun = track ? track->direction(flight.hour) : sunlight(flight.hour);
            bool night = dot(unit(requestCamera.eye), sun) < .075;
            cities->tick(requestCamera,dt,preload || (!window && !o.bench && !sequence),night);
            city=cities->stats();
        }
        TileStatus stream;
        if (tiles) {
            tiles->tick(requestCamera, w, h, !heights.empty(), dt, preload, !bay.empty(),
                        terrain.surface(geographic(requestCamera.eye)));
            stream = tiles->stats();
            flight.followTerrain();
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
                auto idle = [](const TileIoStats& io){return !io.queued && !io.active && !io.ready;};
                bool uploading = stream.uploads || city.uploads;
                if ((idle(stream.io) && idle(city.io) && !uploading) ||
                    ms(Clock::now() - preloadStart) >= o.wait * 1000.) {
                    preload = false;
                    // A coarse parent or the base globe can put the camera
                    // dozens of metres above a low-lying waterfront. Restore
                    // the requested fix once its local height data is in.
                    if (!o.cameras.empty()) {
                        flight.cam=o.cameras[frame].camera;
                        flight.followTerrain();
                    } else if(o.camera && !o.agl) {
                        flight.cam.eye = o.camera->eye;
                        flight.cam.constrain(terrain);
                    }
                    if(deferOrbit)beginOrbit();
                    logReady();
                    gpu.restartHistory();
                    continue;
                }
                if (uploading) {
                    gpu.preload(tiles.get());
                    tiles->submitted();
                    if(cities)cities->submitted();
                } else std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
        }
        const Observation* station=nullptr;
        if(flight.observations) {
            enableWeather();
            observations->track(flight,!window);
            station=observations->current();
        }
        const auto& cam = flight.cam;
        auto uniforms = frameOf(cam, w, h, flight.worldTime, flight.hour, o.exposure, flight.debug, track);
        uniforms.metering.x=o.fixedExposure ? 1.f : 0.f;
        flight.sky.apply(uniforms,flight.worldTime);
        if (window)
            ui.env.apply(uniforms);
        else if (o.wind)
            o.wind->apply(uniforms);
        else if (!o.cameras.empty() && o.cameras[frame].wind)
            o.cameras[frame].wind->apply(uniforms);
        if (!window && !o.lightning)
            uniforms.advection.w = 0;
        if (!detail.empty())
            uniforms.eye.w = detailExtent;
        uniforms.grid.w = heights.empty() ? 0.f : 1.f;
        uniforms.bay.w = bay.empty() ? 0.f : 1.f;
        if (!survey.empty())
            uniforms.survey = {float(surveyX),float(surveyZ),float(1./surveySpan),float(surveyTop)};
        uniforms.shadow.w = o.shadows ? 1.f : 0.f;
        if (!o.trees)
            uniforms.surfaceOrigin.w = -1.f;
        uniforms.stream.y = float(stream.resident);
        uniforms.stream.w = flight.clouds ? 1.f : 0.f;
        stormLight(uniforms,flight.worldTime);
        surfaceResolution(uniforms, ui.env.waves, flight.worldTime, terrain.surface(geographic(cam.eye)));
        auto patches = visiblePatches(uniforms, o.cull);
        // The FPS indicator measures presentations only. Still captures have no display refresh.
        auto geo = geographic(cam.eye);
        if (ui.destination && !flight.journey) {
            auto at = ui.destination->target;
            if (!flight.globe || std::abs(geo.lat - at.lat) > .0001 || std::abs(geo.lon - at.lon) > .0001 ||
                flight.globe->anchor)
                ui.destination.reset();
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
            .creditsOnly = !flight.showHud && !ui.searching(),
            .swiss = stream.swiss || (!heights.empty() && geo.alt < 420000 && std::abs(geo.lat - centerLat) < 7 &&
                     std::abs(geo.lon - centerLon) < 9),
            .bay = !bay.empty() && geo.alt < 420000. && std::abs(geo.lat - bayLat) < 3. &&
                   std::abs(geo.lon - bayLon) < 4.,
            .forest = o.trees && uniforms.site.w > 0 && geo.alt < 12000.,
            .orbit = flight.orbit.has_value(),
            .walking = flight.groundHeight.has_value(),
            .target = flight.orbit && flight.orbit->object ? flight.orbit->object->name : std::string_view{},
            .targetM = flight.orbit && flight.orbit->object ? geographic(flight.orbit->focus).alt : 0.,
            .globe = flight.inMap(),
            .streaming = bool(tiles),
            .online = stream.online,
            .view = flight.view,
            .debug = flight.debug,
            .resident = stream.resident,
            .wanted = stream.wanted,
            .matched = stream.matched,
            .zoom = stream.zoom,
            .queued = stream.io.queued + stream.io.active + stream.io.ready,
            .photoZoom = stream.photoZoom,
            .elevationZoom = stream.elevationZoom,
            .surveysWanted = stream.surveysWanted,
            .localHour = flight.localTime(),
            .uploads = stream.uploads,
            .failures = stream.io.failures,
            .clouds = flight.clouds,
            .weather = weatherName(flight.sky.closest()),
            .station = flight.observations ? observations->label() : std::string_view{},
            .nightRoads = city.lights > 0,
            .radiance = city.radiance > 0,
            .oceanColour = oceanColour,
            .coastalSurvey = stream.coastalSurvey,
            .opticalDepth = stream.opticalDepth,
            .usSurvey = stream.us,
            .nycSurvey = stream.nyc,
            .vectorTiles = city.matched,
            .buildings = city.buildings,
            .trees = city.trees,
            .traveling = flight.journey.has_value(),
            .destination = ui.destination ? &*ui.destination : nullptr};
        auto vertices = makeHud(stats, ui, flight);
        if (!window && frame + 1 == end)
            shot = o.still;
        if (!o.sequence.empty()) {
            char name[48];
            std::snprintf(name, sizeof(name), "frame-%06d.png", frame);
            shot = o.sequence / name;
        }
        // A PNG is an independent exposure at one recorded pose. Retain
        // interactive history for continuous video unless explicitly asked
        // to supersample each frame. Only the last draw develops the HUD.
        const int requested = o.samples ? o.samples : o.msaa;
        if (!window && gpu.temporalEnabled() && (!shot.empty() || (raw.is_open() && requested))) {
            int samples = requested ? requested : 8;
            uniforms.metering.z = float(samples);
            gpu.restartHistory();
            for (int k = 1; k < samples; ++k) {
                gpu.draw(uniforms, patches, {}, {}, tiles.get());
                if (tiles)
                    tiles->submitted();
                if(cities)cities->submitted();
            }
        }
        auto t = gpu.draw(uniforms, patches, vertices, shot, tiles.get(),
                          raw.is_open() ? &raw : nullptr);
        if (!t.drawn)
            continue;
        if (tiles)
            tiles->submitted();
        if(cities)cities->submitted();
        const bool saved = !shot.empty() || raw.is_open();
        if (saved && poses.is_open())
            recordPose(poses, sequence ? frame : 0, flight, geo, {w, h}, o.exposure,uniforms,station,track);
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
    auto peak = gpu.peaks();
    if (peak.people)
        std::printf("Pedestrians: %u visible, %u peak\n",scene.people,peak.people);
    if (scene.triangles)
        std::printf("Objects: %u buildings (%u detailed), %u trees, %u cars, %u boats, %u casters, %u "
                    "triangles, %u overflows\n",
                    scene.buildings, scene.full, scene.trees, scene.cars, scene.boats, scene.casters,
                    scene.triangles, scene.overflows);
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
                    s.matched, s.wanted, s.resident, totalSlots, (unsigned long long)s.loaded,
                    (unsigned long long)s.evictions, (unsigned long long)s.io.hits,
                    (unsigned long long)s.io.downloads, (unsigned long long)s.io.bytes,
                    (unsigned long long)s.io.failures);
    }
    if(cities) {
        auto c = cities->stats();
        if (c.radianceWanted)
            std::printf("VIIRS radiance: %u/%u pages\n", c.radiance, c.radianceWanted);
        if (c.lightsWanted)
            std::printf("Night roads: %u/%u pages\n", c.lights, c.lightsWanted);
        std::printf("City tiles: %u/%u | %u/%u slots | %u buildings, %u trees, %u distant blocks on %u pages | %llu loaded, %llu evicted | %llu cached, %llu downloads, %llu bytes, %llu failures\n",
            c.matched, c.wanted,c.resident,allCitySlots,c.buildings,c.trees,c.blocks,c.backdrop,(unsigned long long)c.loaded,(unsigned long long)c.evicted,
            (unsigned long long)c.io.hits,(unsigned long long)c.io.downloads,(unsigned long long)c.io.bytes,(unsigned long long)c.io.failures);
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
            SDL_CreateWindow("Frog Engine  /  Loading Earth...", options.size.width, options.size.height, flags),
            SDL_DestroyWindow);
        if (!window)
            throw std::runtime_error(SDL_GetError());
        SDL_SetWindowMinimumSize(window.get(), 640, 440);
        SDL_SetWindowProgressState(window.get(), SDL_PROGRESS_STATE_INDETERMINATE);
        SDL_PumpEvents();
        return frog::run(options, window.get());
    } catch (const std::exception& e) {
        std::fprintf(stderr, "frog: %s\n", e.what());
        return 1;
    }
}
