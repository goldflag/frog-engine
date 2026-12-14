#include "hud.hpp"
#include "bay_flight.hpp"
#include "places.hpp"
#include "tiles.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>

namespace frog {
namespace {

using Text = std::string_view;
struct Color {
    float r, g, b, a;
};
constexpr Color white{0.97f, 0.99f, 1.f, 1.f};
constexpr Color mist{0.83f, 0.91f, 0.96f, 0.96f};
constexpr Color lime{0.61f, 1.f, 0.26f, 1.f};
constexpr Color rule{0.94f, 0.97f, 1.f, 0.44f};
constexpr Color clear{0.006f, 0.012f, 0.024f, 0.f};
constexpr char degree = 127; // last slot in the atlas

// Inter Medium, advances in quarter texels. Rebuild with tools/hud-atlas.py.
constexpr unsigned char advances[96] = {
    43,  53,  86,  108, 109, 168, 111, 54,  62,  62,  90,  113, 53,  78,  53,  63,  110, 70,  104, 106,
    112, 102, 107, 96,  107, 107, 53,  54,  113, 113, 113, 90,  167, 122, 110, 124, 122, 102, 99,  126,
    125, 46,  97,  118, 95,  154, 128, 129, 108, 130, 110, 109, 110, 124, 122, 170, 120, 119, 109, 62,
    63,  62,  80,  78,  58,  96,  104, 98,  104, 99,  65,  105, 102, 44,  44,  95,  44,  150, 102, 102,
    104, 104, 66,  92,  58,  102, 98,  140, 95,  98,  95,  76,  60,  76,  113, 77,
};

template <typename... Args> std::string format(const char* fmt, Args... args) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), fmt, args...);
    return buf;
}

// Tabular numerals keep live telemetry from moving as the camera flies.
float advance(char c) {
    return c >= '0' && c <= '9' ? 27.5f : advances[c - ' '] * 0.25f;
}

float measure(Text text, float em, float tracking) {
    float result = 0;
    for (char c : text)
        result += advance(c) * (em / 42.f) + tracking;
    return result;
}

struct Painter {
    std::vector<HudVertex> vertices;
    float scale;

    void quad(float x, float y, float w, float h, Color top, Color bottom, float u = 192, float v = 448,
              float du = 0, float dv = 0) {
        auto vertex = [this](float px, float py, float tx, float ty, Color c) {
            vertices.push_back(
                {px * scale, py * scale, tx / hudAtlasWidth, ty / hudAtlasHeight, c.r, c.g, c.b, c.a});
        };
        vertex(x, y, u, v, top);
        vertex(x + w, y, u + du, v, top);
        vertex(x, y + h, u, v + dv, bottom);
        vertex(x + w, y, u + du, v, top);
        vertex(x + w, y + h, u + du, v + dv, bottom);
        vertex(x, y + h, u, v + dv, bottom);
    }

    void box(float x, float y, float w, float h, Color c) { quad(x, y, w, h, c, c); }

    float text(float x, float baseline, Text str, float em, Color color, float track = 0) {
        const float k = em / 42.f;
        for (char c : str) {
            if (c != ' ') {
                const int cell = c - ' ';
                const float center = (advance(c) - advances[cell] * 0.25f) * 0.5f;
                // Inset the texture by one texel so filtering never samples a neighboring glyph.
                quad(x + (center - 8) * k, baseline - 43 * k, 62 * k, 62 * k, color, color,
                     float(cell % 16 * 64 + 1), float(cell / 16 * 64 + 1), 62, 62);
            }
            x += advance(c) * k + track;
        }
        return x;
    }

    void centered(float x, float y, Text str, float em, Color c) {
        text(x - measure(str, em, 0) * .5f, y, str, em, c);
    }

    void right(float x, float y, Text str, float em, Color c, float track = 0) {
        text(x - measure(str, em, track), y, str, em, c, track);
    }
};

// The analytical globe can display tile imagery well before the mesh fades in.
// Keep notices visible even when rendering a clean export.
int attribution(Painter& p, float width, float height, const HudStats& s) {
    constexpr Text earth = "NASA Earth Observatory   /   SRTM15+ / GMT   /   Solar System Scope";
    constexpr Text imagery = "EOxCloudless https://cloudless.eox.at by EOX IT Services GmbH";
    constexpr Text sentinel = "(Contains modified Copernicus Sentinel data 2016 & 2017)";
    constexpr Text swiss = "SWISSIMAGE + terrain (c) swisstopo / Mapterhorn";
    constexpr Text tiles = "Terrain Tiles / Mapzen";
    constexpr Color ink{0.99f, 1.f, 1.f, .94f};
    constexpr float em = 11.5f;
    int lines = 0;
    auto row = [&](Text a, Text b = {}, Text c = {}, Text separator = "   /   ") {
        float length = measure(a, em, 0);
        if (!b.empty())
            length += measure(separator, em, 0) + measure(b, em, 0);
        if (!c.empty())
            length += measure(separator, em, 0) + measure(c, em, 0);
        if (length > width - 28)
            return false;
        const float y = height - 9 - 14 * lines++;
        float end = p.text((width - length) * .5f, y, a, em, ink);
        for (Text part : {b, c})
            if (!part.empty()) {
                end = p.text(end, y, separator, em, ink);
                end = p.text(end, y, part, em, ink);
            }
        return true;
    };
    constexpr Text crowns = "Canopy by Meta & WRI 2024, imagery (c) 2016 Maxar";
    constexpr Text cover = "ESA WorldCover 2021";
    bool forestCredits = s.forest || s.bay;
    if (s.bay) {
        constexpr Text streets = "(c) OpenStreetMap contributors / Overture Maps Foundation";
        constexpr Text aerial = "USDA NAIP / USGS 3DEP / U.S. Census Bureau";
        constexpr Text outline = "OpenFreeMap / (c) OpenMapTiles";
        if (row(streets, std::string(outline) + " / " + std::string(aerial),
                std::string(crowns) + " / " + std::string(cover))) {
            forestCredits = false;
        } else if (!row(streets, outline, aerial)) {
            row(streets);
            if (!row(outline, aerial)) {
                row(outline);
                row(aerial);
            }
        }
    }
    if (forestCredits) {
        if (!row(crowns, cover)) {
            row(crowns);
            row(cover);
        }
    }
    const bool useRegional = s.altitudeM < 420000. || (s.resident > 0 && s.altitudeM < 4500000.);
    if (!useRegional) {
        row(earth);
    } else {
        const Text relief = s.streaming ? tiles : Text{};
        const Text local = s.swiss ? swiss : Text{};
        if (!s.swiss && row(earth, relief, std::string(imagery) + " " + std::string(sentinel)))
            return lines;
        if (!row(earth, relief, local)) {
            row(earth);
            row(s.swiss ? local : relief, s.swiss ? relief : Text{});
        }
        if (!row(imagery, sentinel, {}, " ")) {
            row(sentinel);
            row(imagery);
        }
    }
    return lines;
}

std::string solarTime(double hour) {
    const int t = (int(std::lround(std::fmod(hour, 24.) * 60.)) + 1440) % 1440;
    return format("%02d:%02d", t / 60, t % 60);
}
void brand(Painter& p, const HudStats& s, float margin, bool compact) {
    p.quad(margin - 2, margin - 5, 44, 44, lime, lime, 1, 385, 126, 126);
    const float x = margin + 54;
    float at = p.text(x, margin + 12, "FROG ENGINE", 15, white, 1.45f);
    if (!compact) {
        constexpr Text views[] = {"SAN FRANCISCO", "EIGER",     "ALETSCH GLACIER", "STRATOSPHERE",
                                  "ALPINE SUNSET", "EARTH",     "SWISS ALPS",      "SWITZERLAND TO MILAN",
                                  "NIGHT LIGHTS",  "MOUNT FUJI"};
        const int route = (s.autoplay || s.paused) && s.view >= 0 && s.view < int(std::size(views))
                              ? s.view
                              : (s.bay ? 0 : 5);
        at = p.text(at + 11, margin + 12, "/", 14, rule);
        p.text(at + 12, margin + 12, views[route], 13, mist, 1.15f);
    }
    const auto position =
        format("%.4f%c %c   %.4f%c %c", std::abs(s.latitude), degree, s.latitude < 0 ? 'S' : 'N',
               std::abs(s.longitude), degree, s.longitude < 0 ? 'W' : 'E');
    at = p.text(x, margin + 34, position, 13, mist, .18f);
    if (!s.globe && !compact) {
        at = p.text(at + 10, margin + 34, "/", 13, rule);
        at = p.text(at + 10, margin + 34, solarTime(s.localHour), 13, white);
        p.text(at + 6, margin + 34, "SOLAR", 10, mist, .7f);
    }
    if (!s.help && s.destination && !s.debug && s.clouds && !s.search) {
        auto name = Text(s.destination->name);
        while (measure(name, 13, .18f) > 235)
            name.remove_suffix(1);
        p.text(x, margin + 55, name, 13, lime, .18f);
    } else if (!s.help && !s.debug && s.clouds && s.view == 0 && (s.autoplay || s.paused) && !s.search) {
        const char* chapter = bayChapters[0].name;
        for (auto c : bayChapters)
            if (s.tourSeconds >= c.second)
                chapter = c.name;
        int t = int(std::fmod(s.tourSeconds, 3600.));
        float end = p.text(x, margin + 55, format("%02d:%02d", t / 60, t % 60), 12, white);
        end = p.text(end + 11, margin + 55, chapter, 13, lime, .18f);
        if (!compact)
            p.text(end + 13, margin + 55, "<   >", 12, mist);
    } else if (!s.help && (s.debug || !s.clouds)) {
        Text label = s.debug == 1   ? "MESH LEVELS"
                     : s.debug == 2 ? "BARE TERRAIN"
                     : s.debug == 3 ? "TILE LEVELS"
                                    : "";
        float right = p.text(x, margin + 55, label, 11, lime, 1.f);
        if (!s.clouds)
            p.text(right + (s.debug ? 12 : 0), margin + 55, "CLOUDS OFF", 11, mist, 1.f);
    }
}

void performance(Painter& p, const HudStats& s, float x, float y, bool compact) {
    const auto time = [](double ms) { return ms > 0 ? format("%.1f ms", ms) : "--"; };
    if (!compact) {
        const double count = static_cast<double>(s.triangles);
        const auto tris = count >= 1e6   ? format("%.2fM", count / 1e6)
                          : count >= 1e3 ? format("%.1fk", count / 1e3)
                                         : format("%.0f", count);
        p.text(x - 214, y + 12, "CPU", 11, mist, 0.65f);
        p.right(x - 116, y + 12, time(s.cpuMs), 13, white);
        p.text(x - 98, y + 12, "GPU", 11, mist, 0.65f);
        p.right(x, y + 12, time(s.gpuMs), 13, white);
        p.text(x - 214, y + 34, "TRI", 11, mist, 0.65f);
        p.right(x - 116, y + 34, tris, 13, white);
        p.text(x - 98, y + 34, "MEM", 11, mist, 0.65f);
        const auto memory = s.memoryMiB >= 1024 ? format("%.1f GiB", s.memoryMiB / 1024)
                            : s.memoryMiB > 0   ? format("%.0f MiB", s.memoryMiB)
                                                : "--";
        p.right(x, y + 34, memory, 13, white);
        p.box(x - 234, y + 1, 1, 33, rule);
        x -= 254;
    }
    p.right(x, y + 27, "FPS", 12, lime, 0.8f);
    p.right(x - 32, y + 27, s.fps > 0 ? format("%.0f", s.fps) : "--", 28, white);
}

void streaming(Painter& p, const HudStats& s, float x, float y, bool compact) {
    if (s.destination && !s.traveling && s.altitudeM > s.destination->target.alt * 1.01 && !s.online &&
        !s.help && !s.debug) {
        p.right(x, y, "OFFLINE    REGIONAL MAP", 11.5f, mist, .48f);
        return;
    }
    if (s.help || (!s.wanted && s.debug != 3))
        return;
    if (!s.streaming) {
        p.right(x, y, "STREAMING OFF", 11, mist, .75f);
        return;
    }
    const char* mode = s.online ? "ONLINE" : "OFFLINE";
    const auto status = s.wanted ? format("%s    %d/%d TILES    Z%d", mode, s.matched, s.wanted, s.zoom)
                                 : format("%s    BASE MAP", mode);
    p.right(x, y, status, 11.5f, mist, .48f);
    if (s.debug == 3) {
        p.right(x, y + 18,
                format("CACHE %d/%d    QUEUE %d    UP %d    ERR %llu", s.resident, capacity, s.queued,
                       s.uploads, static_cast<unsigned long long>(s.failures)),
                compact ? 10.5f : 11.5f, mist, .36f);
    }
}

void instruments(Painter& p, const HudStats& s, float x, float y, bool narrow) {
    auto reading = [&](float offset, Text label, Text value, Text unit = {}) {
        p.text(x + offset, y - 29, label, 11, mist, 1.35f);
        const float end = p.text(x + offset, y, value, 23, white);
        if (!unit.empty())
            p.text(end + 5, y, unit, 13, mist);
    };
    if (s.altitudeM >= 10000.)
        reading(0, "ALTITUDE", format(s.altitudeM >= 100000. ? "%.0f" : "%.1f", s.altitudeM * .001), "km");
    else
        reading(0, "ALTITUDE", format("%.0f", s.altitudeM), "m");
    if (s.globe) {
        reading(129, "SOLAR TIME", solarTime(s.localHour));
        return;
    }
    if (s.speedMps >= 10000.)
        reading(129, "SPEED", format(s.speedMps >= 100000. ? "%.0f" : "%.1f", s.speedMps * .001), "km/s");
    else
        reading(129, "SPEED", format("%.0f", s.speedMps), "m/s");
    if (!narrow) {
        int heading = int(std::round(std::fmod(s.headingDeg, 360.)) + 360) % 360;
        constexpr Text compass[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
        reading(267, "HEADING", format("%03d%c", heading, degree), compass[((heading + 22) / 45) % 8]);
    }
}

void keyHint(Painter& p, float x, float y, Text key, Text action, Color ink) {
    p.box(x, y - 16, 22, 22, ink);
    p.centered(x + 11, y, key, 13, {.012f, .024f, .036f, 1.f});
    p.text(x + 31, y, action, 14, white);
}

void controls(Painter& p, float x, float bottom, float available) {
    struct Row {
        Text key, action, other, second;
    };
    constexpr Row rows[] = {{"0", "San Francisco", "Pinch", "Zoom globe"},
                            {"1 - 4", "Alpine flights", "Drag", "Pan globe / look"},
                            {"5", "Earth from space", "Right drag", "Tilt globe"},
                            {"6", "Dive to the Alps", "Wheel", "Zoom / flight speed"},
                            {"7", "Fly to Milan", "2x click", "Focus on terrain"},
                            {"8", "Night lights", "G", "Globe above you"},
                            {"9", "Circle Mount Fuji", "Left / Right", "Bay chapters"},
                            {"Space", "Play / pause", "O", "Orbit point"},
                            {"T", "Day cycle", "W / S", "Forward / back"},
                            {"[ / ]", "Time +/- 15 min", "A / D", "Move sideways"},
                            {"C", "Clouds", "Q / E", "Down / up"},
                            {"L", "Terrain overlays", "Shift", "Boost"},
                            {"F", "Find a place", "Enter", "Fly to selection"},
                            {"F12", "Screenshot", "+ / -", "Field of view"},
                            {"Tab", "Instruments", "Esc", "Quit"}};
    constexpr float line = 20, height = 66 + line * std::size(rows);
    const float width = std::min(544.f, available);
    const float top = bottom - height;
    x -= width;
    p.box(x, top, width, height, {.006f, .013f, .023f, .94f});
    p.box(x, top, width, 2, lime);
    const float left = x + 18, right = x + width * .5f + 11;
    p.text(left, top + 28, "VIEWS & WORLD", 12, white, 1.25f);
    p.text(right, top + 28, "NAVIGATION", 12, white, 1.25f);
    p.box(x + 18, top + 42, width - 36, 1, {.65f, .83f, .95f, .25f});
    float y = top + 64;
    for (auto r : rows) {
        p.text(left, y, r.key, 13, lime);
        p.text(left + 69, y, r.action, 13, white);
        p.text(right, y, r.other, 13, lime);
        p.text(right + 84, y, r.second, 13, white);
        y += line;
    }
}

float hudScale(float w, float h) {
    return std::min({w / 540, h / 510, std::max(1.f, std::min(w / 1440, h / 900))});
}
struct Panel {
    float x, y, width;
    static constexpr float height = 310, rows = 105, line = 32;
    Panel(float w, float h) : x(std::max(16.f, (w - 552.f) * .5f)), y((h - height) * .5f), width(w - 2 * x) {}
};
void findPlace(Painter& p, float width, float height, const Places& search) {
    Panel panel(width, height);
    auto x = panel.x, y = panel.y, w = panel.width;
    p.box(0, 0, width, height, {.001f, .003f, .005f, .2f});
    p.box(x, y, w, Panel::height, {.006f, .013f, .023f, .97f});
    p.box(x, y, w, 2, lime);
    p.text(x + 20, y + 27, "FLY TO", 12, lime, 1.6f);
    p.right(x + w - 20, y + 27, "ESC    Close", 12, mist);
    auto text = search.text();
    while (measure(text, 19, 0) > w - 62)
        text.remove_prefix(1);
    if (text.empty())
        p.text(x + 25, y + 61, "City, landmark or latitude, longitude", 18, {.53f, .64f, .72f, .85f});
    float caret = p.text(x + 20, y + 61, text, 19, white);
    p.box(caret + 1, y + 43, 1.5f, 22, lime);
    p.box(x + 20, y + 74, w - 40, 1, rule);
    p.text(x + 20, y + 96, text.empty() ? "FEATURED" : "MATCHES", 10.5f, mist, 1.4f);
    p.right(x + w - 20, y + 96, "LATITUDE        LONGITUDE", 10.5f, mist, .55f);
    if (search.results().empty()) {
        p.centered(x + w / 2, y + 170, "No match found", 16, white);
        p.centered(x + w / 2, y + 198, "Try a city name or decimal coordinates like 46.58, 8.01", 13, mist);
    }
    int row = 0;
    for (const Place& place : search.results()) {
        float top = y + Panel::rows + row * Panel::line;
        bool selected = search.index() == row;
        if (selected) {
            p.box(x + 10, top, w - 20, Panel::line, {.064f, .133f, .102f, 1});
            p.box(x + 10, top, 2, Panel::line, lime);
        }
        Text name = place.name, region = place.region;
        while (measure(name, 15, 0) > w - 240)
            name.remove_suffix(1);
        float right = p.text(x + 20, top + 21, name, 15, selected ? lime : white);
        if (right + 12 + measure(region, 12, 0) < x + w - 194)
            p.text(right + 12, top + 21, region, 12, mist);
        const auto& at = place.target;
        p.right(x + w - 112, top + 21, format("%.4f%c %c", std::abs(at.lat), degree, at.lat < 0 ? 'S' : 'N'),
                12, mist);
        p.right(x + w - 20, top + 21, format("%.4f%c %c", std::abs(at.lon), degree, at.lon < 0 ? 'W' : 'E'),
                12, mist);
        ++row;
    }
    p.box(x + 20, y + 276, w - 40, 1, {.4f, .46f, .51f, .42f});
    p.text(x + 20, y + 297, "Up / Down   Select", 12, mist);
    p.right(x + w - 20, y + 297, "Enter   Daylight      Shift + Enter   Keep sun", 12, mist);
}
} // namespace

int searchRow(float w, float h, float x, float y) {
    float scale = hudScale(w, h);
    if (scale <= 0.)
        return -1;
    Panel panel(w / scale, h / scale);
    if (x / scale < panel.x || x / scale > panel.x + panel.width)
        return -1;
    return int(std::floor((y / scale - panel.y - Panel::rows) / Panel::line));
}

std::vector<HudVertex> makeHud(const HudStats& s) {
    if (!s.width || !s.height)
        return {};
    const float w = float(s.width), h = float(s.height);
    const float scale = hudScale(w, h);
    const float width = w / scale, height = h / scale;
    const bool compact = width < 810;
    const float margin = compact ? 18.f : 30.f;
    const float right = width - margin;
    Painter p{{}, scale};
    p.vertices.reserve(s.creditsOnly ? 1700 : s.help ? 5400 : 3100);
    if (!s.creditsOnly) {
        p.quad(0, 0, width, 145, {.006f, .012f, .024f, .60f}, clear);
        p.quad(0, height - 175, width, 175, clear, {.006f, .012f, .024f, .75f});
    }
    int lines = attribution(p, width, height, s);
    if (!s.creditsOnly) {
        // At small window heights leave the silhouette of the globe clear.
        const float bottom = height - (lines == 1 && height < 650 ? 39 : 42 + 14 * (std::max(2, lines) - 1));
        brand(p, s, margin, compact);
        performance(p, s, right, margin, compact);
        streaming(p, s, right, margin + 55, compact);
        instruments(p, s, margin, bottom, width < 590);
        if (!compact) {
            p.right(right - 132, bottom - 9,
                    s.traveling  ? "FLYING TO"
                    : s.globe    ? "GLOBE"
                    : s.paused   ? "PAUSED"
                    : s.autoplay ? "AUTOPLAY"
                    : s.orbit    ? "ORBIT"
                                 : "FREE FLIGHT",
                    12, lime, 1.25f);
            p.box(right - 113, bottom - 23, 1, 18, rule);
        }
        keyHint(p, right - 92, bottom - 9, "H", s.help ? "Close" : "Controls", mist);
        if (s.search) {
            findPlace(p, width, height, *s.search);
        } else if (s.help) {
            controls(p, right, bottom - 47, width - 2 * margin);
        } else if (!s.target.empty() && width >= 930) {
            auto label = format("%.*s    /    %.1f m MSL", int(s.target.size()), s.target.data(), s.targetM);
            p.centered(width * .5f, margin + 25, label, 15, white);
        } else if (s.globe && s.altitudeM >= 420000.) {
            const float start = width >= 1040  ? width * .5f - 190
                                : width >= 720 ? width * .5f - 134
                                               : width * .5f;
            keyHint(p, start, bottom - 9, "6", "Dive to the Alps", lime);
            if (width >= 720)
                keyHint(p, start + 158, bottom - 9, "0", "San Francisco", lime);
            if (width >= 1040)
                keyHint(p, start + 288, bottom - 9, "F", "Find a place", mist);
        } else if (s.globe && width >= 760) {
            keyHint(p, width * .5f - 43, bottom - 9, "F", "Find a place", lime);
        }
    }
    return std::move(p.vertices);
}
} // namespace frog
