#include "hud_painter.hpp"

namespace frog::hud {
void icon(Painter& p, Icon glyph, float x, float y, Color c) {
    auto line = [&](float a, float b, float u, float v, float weight = 1.8f) {
        p.line(x + a, y + b, x + u, y + v, c, weight);
    };
    auto dot = [&](float a, float b, float r) { p.disc(x + a, y + b, r, c); };
    switch (glyph) {
    case Icon::Search:
        p.disc(x - 2, y - 2, 8, c, true);
        line(3, 3, 9, 9, 2.1f);
        break;
    case Icon::Close:
        line(-5.7f, -5.7f, 5.7f, 5.7f);
        line(-5.7f, 5.7f, 5.7f, -5.7f);
        break;
    case Icon::Pin:
        p.disc(x, y - 3, 6.8f, c, true);
        dot(0, -3, 2.3f);
        line(-5.4f, .4f, .5f, 8.6f);
        line(5.4f, .4f, -.5f, 8.6f);
        break;
    case Icon::Tours:
        p.triangle(x - 8, y - 2, x + 10, y - 9, x - 1, y + 1, c);
        p.triangle(x + 1, y + 3, x + 10, y - 9, x + 4, y + 10, c);
        line(-1, 1, -1, 6, 1.4f);
        line(-1, 6, 2, 3, 1.4f);
        break;
    case Icon::Sun:
        p.disc(x, y, 5.8f, c, true);
        for (int i = 0; i < 8; i++) {
            float u = std::cos(i * float(45 * rad)), v = std::sin(i * float(45 * rad));
            line(7.2f * u, 7.2f * v, 10.4f * u, 10.4f * v, 1.7f);
        }
        break;
    case Icon::Moon:
        for (int i = 0; i < 16; i++) {
            float a = float(240. - i * 16.) * rad;
            float b = a - 16.f * rad;
            line(8 * std::cos(a), 8 * std::sin(a), 8 * std::cos(b), 8 * std::sin(b));
        }
        for (int i = 0; i < 12; i++) {
            float a = float(188. - i * 9.) * rad;
            float b = a - 9.f * rad;
            line(4 + 8 * std::cos(a), -6 + 8 * std::sin(a), 4 + 8 * std::cos(b), -6 + 8 * std::sin(b));
        }
        break;
    case Icon::Play:
        p.triangle(x - 4, y - 6.8f, x + 7, y, x - 4, y + 6.8f, c);
        break;
    case Icon::Pause:
        p.rounded({x - 5, y - 6, 3.5f, 12}, 1, c);
        p.rounded({x + 1.5f, y - 6, 3.5f, 12}, 1, c);
        break;
    case Icon::Stop:
        p.rounded({x - 6, y - 6, 12, 12}, 2.5f, c);
        break;
    case Icon::Next:
    case Icon::Prev: {
        float k = glyph == Icon::Next ? 1 : -1;
        line(-2.5f * k, -6, 3.3f * k, .5f);
        line(-2.5f * k, 6, 3.3f * k, -.5f);
        break;
    }
    case Icon::Arrow:
        line(-6, 0, 6, 0);
        line(1, -5, 6.6f, .6f);
        line(1, 5, 6.6f, -.6f);
        break;
    case Icon::Chevron:
        line(-4.5f, -2, .6f, 2.5f);
        line(4.5f, -2, -.6f, 2.5f);
        break;
    case Icon::Plus:
        line(0, -7.5f, 0, 7.5f, 2.f);
        [[fallthrough]];
    case Icon::Minus:
        line(-7.5f, 0, 7.5f, 0, 2.f);
        break;
    case Icon::Layers:
        line(-9, .5f, .4f, 5.f);
        line(-.4f, 5.f, 9, .5f);
        line(-9, 5, .4f, 9.5f);
        line(-.4f, 9.5f, 9, 5);
        p.triangle(x - 10, y - 4, x, y - 9, x + 10, y - 4, c);
        p.triangle(x - 10, y - 4, x, y + 1, x + 10, y - 4, c);
        break;
    case Icon::Help:
        p.centered(x, y + 6.5f, "?", 19, c);
        break;
    case Icon::Home:
        line(-9, 0, .5f, -8.4f);
        line(9, 0, -.5f, -8.4f);
        line(-6.5f, -2, -6.5f, 7.8f);
        line(6.5f, -2, 6.5f, 7.8f);
        line(-7, 7, 7, 7);
        line(0, 2, 0, 7, 3);
        break;
    case Icon::Return:
        line(-7, 0, 7, 0);
        line(-7.4f, 0, -1, -6);
        line(-7.4f, 0, -1, 6);
        break;
    }
}

bool View::button(Control c, bool on, bool filled) {
    bool over = ui.add(c);
    bool down = over && c.matches(ui.pressed);
    if (on || filled || over)
        p.rounded(c.bounds, 8, down ? divider : on ? accent : over ? hover : slate);
    return over;
}

void View::key(Rect b, Text name) {
    p.rounded(b, 5, divider);
    p.rounded(b.inset(1), 4, slate);
    p.label(b, name, 12, mist);
}

void View::close(Rect b) {
    bool hot = button({Action::Close, b, 0, "Close  (Esc)"});
    icon(p, Icon::Close, b.cx(), b.cy(), hot ? white : mist);
}

void View::toggle(Rect b, Text label, bool checked, Action action) {
    bool hot = button({action, b});
    p.text(b.x + 7, b.cy() + 5, label, 14, white);
    Rect track{b.right() - 43, b.cy() - 10, 36, 20};
    p.rounded(track, 10, checked ? lime : divider);
    p.disc(track.x + (checked ? 26 : 10), track.cy(), 7.8f, checked ? dark : hot ? white : mist);
}

void View::slider(Rect b, Action action, double value, bool daylight) {
    Control control{action, b};
    bool hot = ui.add(control) || control.matches(ui.pressed);
    const float x = b.x + 8, y = b.cy(), length = b.w - 16;
    const float slide = length * float(std::clamp(value, 0., 1.));
    p.rounded({x, y - 2.5f, length, 5}, 2.5f, divider);
    if (daylight) {
        const float edge = length * float(ui.env.sunrise(s.latitude) / 24.);
        const float sun = std::max(0.f, length - 2 * edge);
        if (sun > 0)
            p.rounded({x + edge, y - 2.5f, sun, 5}, 2.5f, {.99f, .54f, .14f, 1});
    } else if (slide > 0) {
        p.rounded({x, y - 2.5f, slide, 5}, 2.5f, lime);
    }
    p.disc(x + slide, y, hot ? 10 : 8.6f, ink);
    p.disc(x + slide, y, hot ? 8.5f : 7, hot ? lime : white);
}

void View::tooltip() {
    if (ui.hoverTime < .42 || ui.pressed.action != Action::None)
        return;
    auto target = ui.hit(ui.mouseX, ui.mouseY);
    if (target.tip.empty() || !target.matches(ui.hover))
        return;
    float w = measure(target.tip, 13) + 24;
    auto a = target.bounds;
    float y = a.y > height * .5f ? a.y - 39 : a.bottom() + 8;
    Rect b{std::clamp(a.cx() - w * .5f, 8.f, width - w - 8), y, w, 31};
    if (a.w < 60 && a.right() >= width - 82) {
        b.x = a.x - w - 8;
        b.y = a.cy() - b.h * .5f;
    }
    p.card(b, 8);
    p.label(b, target.tip, 13, white);
}
} // namespace frog::hud
