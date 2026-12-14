#include "hud.hpp"

#include <algorithm>
#include <cmath>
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

    void right(float x, float y, Text str, float em, Color c, float track = 0) {
        text(x - measure(str, em, track), y, str, em, c, track);
    }
};

void attribution(Painter& p, float width, float height, bool swiss) {
    constexpr Text source = "EOxCloudless cloudless.eox.at by EOX IT Services GmbH";
    constexpr Text dataset = "(Contains modified Copernicus Sentinel data 2016 & 2017)";
    constexpr float em = 11.5f;
    const auto text = std::string(source) + " " + std::string(dataset);
    const Text extra = swiss ? "   /   SWISSIMAGE + terrain (c) swisstopo / Mapterhorn" : "";
    const float w = measure(text, em, 0) + measure(extra, em, 0);
    Color ink{0.99f, 1.f, 1.f, 0.92f};
    if (width > w + 32) {
        const float x = p.text((width - w) / 2, height - 9, source, em, ink);
        float end = p.text(x + measure(" ", em, 0), height - 9, dataset, em, ink);
        p.text(end, height - 9, extra, em, ink);
    } else {
        if (swiss) {
            p.text((width - measure(extra, em, 0)) / 2, height - 9, extra, em, ink);
            height -= 14;
        }
        p.text((width - measure(source, em, 0)) / 2, height - 23, source, em, ink);
        p.text((width - measure(dataset, em, 0)) / 2, height - 9, dataset, em, ink);
    }
}

void brand(Painter& p, const HudStats& s, float margin, bool compact) {
    p.quad(margin - 2, margin - 5, 44, 44, lime, lime, 1, 385, 126, 126);
    const float x = margin + 54;
    float at = p.text(x, margin + 12, "FROG ENGINE", 15, white, 1.45f);
    if (!compact) {
        at = p.text(at + 11, margin + 12, "/", 14, rule);
        p.text(at + 12, margin + 12, "SWISS ALPS", 13, mist, 1.15f);
    }
    const auto position =
        format("%.4f%c %c   %.4f%c %c", std::abs(s.latitude), degree, s.latitude < 0 ? 'S' : 'N',
               std::abs(s.longitude), degree, s.longitude < 0 ? 'W' : 'E');
    p.text(x, margin + 34, position, 13, mist, 0.18f);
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

void instruments(Painter& p, const HudStats& s, float x, float y) {
    int heading = int(std::round(std::fmod(s.headingDeg, 360.0)) + 360) % 360;
    constexpr Text compass[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    auto reading = [&](float offset, Text label, Text value, Text unit) {
        p.text(x + offset, y - 29, label, 11, mist, 1.35f);
        const float end = p.text(x + offset, y, value, 23, white);
        p.text(end + 5, y, unit, 13, mist);
    };
    reading(0, "ALTITUDE", format("%.0f", s.altitudeM), "m");
    reading(124, "SPEED", format("%.0f", s.speedMps), "m/s");
    reading(237, "HEADING", format("%03d%c", heading, degree), compass[((heading + 22) / 45) % 8]);
}

void controls(Painter& p, float x, float y) {
    struct Row {
        Text key, action;
    };
    constexpr Row rows[] = {{"W / S", "Forward / back"},
                            {"A / D", "Left / right"},
                            {"Q / E", "Down / up"},
                            {"Drag", "Look around"},
                            {"Wheel", "Speed / orbit zoom"},
                            {"Shift", "Boost"},
                            {"1 - 4", "Camera presets"},
                            {"+ / -", "Zoom in / out"},
                            {"Space", "Toggle autoplay"},
                            {"O", "Toggle terrain orbit"},
                            {"2x click", "Orbit this point"},
                            {"L", "Level of detail"},
                            {"[ / ]", "Time - / + 15 min"},
                            {"T", "Solar cycle"},
                            {"F12", "Screenshot"},
                            {"Tab", "Toggle HUD"},
                            {"Esc", "Quit"}};
    constexpr float line = 19, width = 276;
    constexpr float height = 68 + line * (sizeof(rows) / sizeof(rows[0]));
    y -= height;
    x -= width;
    p.box(x, y, width, height, {0.006f, 0.013f, 0.023f, 0.94f});
    p.box(x, y, width, 2, lime);
    p.text(x + 19, y + 29, "FLIGHT CONTROLS", 12, white, 1.25f);
    p.box(x + 19, y + 43, width - 38, 1, {0.65f, 0.83f, 0.95f, 0.25f});
    y += 67;
    for (auto row : rows) {
        p.text(x + 19, y, row.key, 13, lime);
        p.text(x + 100, y, row.action, 13, white);
        y += line;
    }
}

} // namespace

std::vector<HudVertex> makeHud(const HudStats& s) {
    if (!s.width || !s.height)
        return {};
    const float w = float(s.width), h = float(s.height);
    const float scale = std::min({w / 540, h / 540, std::max(1.f, std::min(w / 1440, h / 900))});
    const float width = w / scale, height = h / scale;
    const bool compact = width < 750;
    const float margin = compact ? 18.f : 30.f;
    const float right = width - margin;
    const float bottom = height - (compact ? 52 : 44);

    Painter p{{}, scale};
    p.vertices.reserve(s.creditsOnly ? 1000 : s.help ? 3800 : 2300);
    if (!s.creditsOnly) {
        p.quad(0, 0, width, 132, {0.006f, 0.012f, 0.024f, 0.57f}, clear);
        p.quad(0, height - 156, width, 156, clear, {0.006f, 0.012f, 0.024f, 0.70f});
        brand(p, s, margin, compact);
        performance(p, s, right, margin, compact);
        instruments(p, s, margin, bottom);
        if (!compact) {
            p.right(right - 132, bottom - 9,
                    s.autoplay ? "AUTOPLAY"
                    : s.orbit  ? "ORBIT"
                               : "FREE FLIGHT",
                    12, lime, 1.25f);
            p.box(right - 113, bottom - 23, 1, 18, rule);
        }
        p.box(right - 92, bottom - 25, 22, 22, mist);
        p.text(right - 86, bottom - 9, "H", 13, {0.012f, 0.024f, 0.036f, 1.f});
        p.text(right - 61, bottom - 9, s.help ? "Close" : "Controls", 14, white);
        if (s.help)
            controls(p, right, bottom - 48);
    }
    attribution(p, width, height, s.swiss);
    return std::move(p.vertices);
}

} // namespace frog
