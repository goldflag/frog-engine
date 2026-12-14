#pragma once
#include "hud.hpp"
#include "explorer.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>

namespace frog::hud {
using Text = std::string_view;
struct Color {
    float r, g, b, a;
};
constexpr Color white{0.97f, 0.99f, 1.f, 1.f};
constexpr Color mist{.51f, .60f, .69f, 1};
constexpr Color slate{.016f, .024f, .036f, 1};
constexpr Color ink{.0045f, .009f, .015f, .965f};
constexpr Color shadow{.0002f, .0004f, .001f, .32f};
constexpr Color hover{.052f, .072f, .089f, 1};
constexpr Color accent{.043f, .091f, .048f, 1};
constexpr Color divider{.095f, .115f, .144f, .62f};
constexpr Color dark{.009f, .023f, .015f, 1};
constexpr Color coral{1.f, .147f, .088f, 1.f};
constexpr Color lime{.565f, .902f, .18f, 1};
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
inline char glyph(char c) {
    return c < ' ' || static_cast<unsigned char>(c) > 127 ? '?' : c;
}

inline float advance(char c) {
    c = glyph(c);
    return c >= '0' && c <= '9' ? 27.5f : advances[c - ' '] * 0.25f;
}

inline float measure(Text text, float em, float tracking = 0) {
    float result = 0;
    for (char c : text)
        result += advance(c) * (em / 42.f) + tracking;
    return result;
}

struct Painter {
    std::vector<HudVertex> vertices;
    float scale;
    bool halo{true};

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
            c = glyph(c);
            if (c != ' ') {
                const int cell = c - ' ';
                const float center = (advance(c) - advances[cell] * 0.25f) * 0.5f;
                // Inset the texture by one texel so filtering never samples a neighboring glyph.
                quad(x + (center - 8) * k, baseline - 43 * k, 62 * k, 62 * k, color, color,
                     float(cell % 16 * 64 + 1 + (halo ? 0 : 2 * hudAtlasWidth)), float(cell / 16 * 64 + 1),
                     62, 62);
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

    void rounded(Rect b, float r, Color color) {
        r = std::min({r, b.w * .5f, b.h * .5f});
        // The four corners sample quadrants of the same analytical disc.
        if (b.w > 2 * r)
            box(b.x + r, b.y, b.w - 2 * r, b.h, color);
        for (int side : {0, 1}) {
            float x = side ? b.right() - r : b.x;
            if (b.h > 2 * r)
                box(x, b.y + r, r, b.h - 2 * r, color);
            for (int end : {0, 1})
                quad(x, end ? b.bottom() - r : b.y, r, r, color, color, float(side - 3) * hudAtlasWidth,
                     float(end - 1) * hudAtlasHeight, hudAtlasWidth, hudAtlasHeight);
        }
    }

    void disc(float x, float y, float r, Color color, bool ring = false) {
        quad(x - r, y - r, r * 2, r * 2, color, color, (ring ? -6.f : -3.f) * hudAtlasWidth, -hudAtlasHeight,
             2 * hudAtlasWidth, 2 * hudAtlasHeight);
    }

    void line(float x, float y, float u, float v, Color c, float weight = 1.7f) {
        float len = std::hypot(u - x, v - y);
        if (len < .001f)
            return;
        float r = .5f * (weight + 1.f / scale);
        float a = (v - y) * r / len, b = (x - u) * r / len;
        auto vertex = [&](float px, float py, float d) {
            vertices.push_back({px * scale, py * scale, -8.f, d, c.r, c.g, c.b, c.a});
        };
        vertex(x + a, y + b, -1);
        vertex(u + a, v + b, -1);
        vertex(x - a, y - b, 1);
        vertex(u + a, v + b, -1);
        vertex(u - a, v - b, 1);
        vertex(x - a, y - b, 1);
    }

    void triangle(float x, float y, float u, float v, float ax, float ay, Color c) {
        auto vertex = [&](float px, float py) {
            vertices.push_back(
                {px * scale, py * scale, 192.f / hudAtlasWidth, 448.f / hudAtlasHeight, c.r, c.g, c.b, c.a});
        };
        vertex(x, y);
        vertex(u, v);
        vertex(ax, ay);
    }

    void card(Rect area, float radius = 14.f) {
        auto dropped = area.inset(-1);
        dropped.y += 2;
        rounded(dropped, radius + 1, shadow);
        rounded(area, radius, {.089f, .11f, .145f, .8f});
        rounded(area.inset(1), radius - 1, ink);
    }

    void label(Rect b, Text str, float em, Color c) { centered(b.cx(), b.cy() + em * .355f, str, em, c); }

    void fit(float x, float y, Text str, float width, float em, Color c) {
        if (measure(str, em) <= width) {
            text(x, y, str, em, c);
            return;
        }
        while (!str.empty() && measure(str, em) > width - measure("...", em))
            str.remove_suffix(1);
        text(text(x, y, str, em, c), y, "...", em, c);
    }
};

enum class Icon {
    Search,
    Close,
    Pin,
    Tours,
    Sun,
    Moon,
    Play,
    Pause,
    Stop,
    Next,
    Prev,
    Arrow,
    Chevron,
    Plus,
    Minus,
    Layers,
    Help,
    Return,
    Home
};

void icon(Painter&, Icon, float x, float y, Color color = white);

struct View {
    Painter& p;
    Explorer& ui;
    const Flight& flight;
    const HudStats& s;
    float width, height, margin, bottom;
    float top() const { return margin + 58; }
    bool button(Control, bool on = false, bool filled = false);
    void key(Rect, Text);
    void close(Rect);
    void toggle(Rect, Text, bool, Action);
    void slider(Rect, Action, double value, bool daylight = false);
    void panel();
    void environment(Rect);
    void tours(Rect);
    void help(Rect);
    void search(Rect);
    void header();
    void dock();
    void footer();
    void tourBar();
    void labels();
    void tooltip();
};
std::string solarTime(double hour);
Text viewName(int index);
Text weatherTitle(int index);
} // namespace frog::hud
