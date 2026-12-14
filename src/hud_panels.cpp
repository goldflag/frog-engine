#include "hud_painter.hpp"

namespace frog::hud {
void View::search(Rect b) {
    const auto& places = ui.places;
    auto rows = places.results();
    b.h = rows.empty() ? 140.f : 76 + 51 * float(rows.size());
    p.card(b);
    ui.add({Action::PanelBody, b});
    float x = b.x + 18;
    p.text(x, b.y + 26, places.text().empty() ? "Featured places" : "Search results", 13, mist);
    if (rows.empty()) {
        p.text(x, b.y + 61, "No matching places", 16, white);
        p.text(x, b.y + 91, "Try a city or landmark, or enter", 14, mist);
        p.text(x, b.y + 112, "coordinates like 46.58, 8.01", 14, mist);
        return;
    }
    for (int i = 0; i < int(rows.size()); ++i) {
        const auto& place = rows[i];
        Rect r{b.x + 8, b.y + 36 + i * 51, b.w - 16, 49};
        bool selected = i == places.index();
        bool over = button({Action::Result, r, i}, selected);
        icon(p, Icon::Pin, r.x + 19, r.cy(), selected || over ? lime : mist);
        p.fit(r.x + 40, r.y + 21, place.name, r.w - 80, 15, selected ? lime : white);
        if (place.name == "Coordinates")
            p.text(r.x + 40, r.y + 39,
                   format("%.5f%c, %.5f%c", place.target.lat, degree, place.target.lon, degree), 12, mist);
        else
            p.fit(r.x + 40, r.y + 39, place.region, r.w - 56, 12, mist);
        if (selected || over)
            icon(p, Icon::Arrow, r.right() - 18, r.cy(), selected ? lime : white);
    }
    p.box(x, b.bottom() - 35, b.w - 36, 1, divider);
    p.text(x, b.bottom() - 13, "Enter to fly", 12, mist);
    p.right(b.right() - 18, b.bottom() - 13, "Shift + Enter keeps the sun", 12, mist);
}

void View::tours(Rect b) {
    constexpr int ids[] = {worldView, coastView, 0, 10, 11, 12, 13, 9, frontView, 6, 1, 2, 3, 4, 7, 8};
    constexpr Text shortcuts[] = {"0", "1",  "2",  "3",  "4",  "5",  "6", "7", "8",
                                  "9", "F1", "F2", "F3", "F4", "F6", "J", "F7"};
    static_assert(std::size(ids) == lastView && std::size(shortcuts) == lastView + 1);
    p.text(b.x + 20, b.y + 32, "Guided tours", 18, white);
    for (int i = 0; i < int(std::size(ids)); ++i) {
        int view = ids[i];
        float w = (b.w - 34) * .5f;
        Rect item{b.x + 14 + (i % 2) * (w + 6), b.y + 52 + (i / 2) * 40, w, 36};
        bool active = (s.autoplay || s.paused) && s.view == view;
        bool hot = button({Action::Preset, item, view}, active, true);
        p.text(item.x + 12, item.cy() + 5, viewName(view), 14, hot || active ? lime : white);
        p.right(item.right() - 12, item.cy() + 4, shortcuts[view], 12, mist);
    }
}

void View::help(Rect b) {
    p.text(b.x + 20, b.y + 32, "Navigation", 18, white);
    struct Row {
        Text key, action;
    };
    constexpr Row gestures[] = {{"Drag", "Move the map"},
                                {"Scroll or pinch", "Zoom at the pointer"},
                                {"Double-click", "Zoom in here"},
                                {"Shift + drag", "Rotate and tilt"},
                                {"Shift + scroll", "Tilt"},
                                {"Right drag", "Zoom and tilt"},
                                {"Arrows", "Pan"},
                                {"Shift + arrows", "Rotate and tilt"},
                                {"N / U", "North / top down"},
                                {"R", "Reset both"},
                                {"+ / -", "Zoom in / out"},
                                {"Right-click", "Inspect a point"}};
    constexpr Row shortcuts[] = {
        {"F or /", "Find a place"},    {"Space", "Stop or pause"},       {"T", "Play a day"},
        {"[  /  ]", "Time by 15 min"}, {"V / C", "Weather / clouds"},    {"M", "Airport weather"},
        {"J", "World tour"},           {"WASD", "Free flight"},          {"Q / E", "Down / up"},
        {"X / O", "Walk / orbit"},     {"Tab", "Show or hide controls"}, {"F12", "Save screenshot"}};
    auto column = [&](float x, float gap, const auto& rows) {
        float y = b.y + 69;
        for (auto row : rows) {
            p.text(x, y, row.key, 13, lime);
            p.text(x + gap, y, row.action, 13, white);
            y += 23;
        }
    };
    column(b.x + 20, 109, gestures);
    column(b.x + 284, 71, shortcuts);
    p.box(b.x + 20, b.bottom() - 53, b.w - 40, 1, divider);
    p.text(b.x + 20, b.bottom() - 22, "H    Help       Esc    Close panel or quit", 12, mist);
    toggle({b.right() - 225, b.bottom() - 46, 210, 38}, "Performance info   I", ui.stats,
           Action::Diagnostics);
}

void View::panel() {
    if (ui.panel == Panel::None || ui.searching())
        return;
    if (ui.panel == Panel::Point) {
        const float x = ui.pointX * width, y = ui.pointY * height;
        float left = x + 308 < width - 80 ? x + 13 : x - 301;
        Rect b{std::clamp(left, margin, width - 80 - 288), std::clamp(y - 24, top(), bottom - 172), 288, 152};
        p.disc(x, y, 7, ink);
        p.disc(x, y, 5, lime);
        p.card(b);
        ui.add({Action::PanelBody, b});
        close({b.right() - 42, b.y + 8, 34, 34});
        p.text(b.x + 16, b.y + 28, format("%.5f%c,  %.5f%c", ui.point.lat, degree, ui.point.lon, degree), 15,
               white);
        p.text(b.x + 16, b.y + 49, format("Terrain elevation   %.0f m", ui.point.alt), 13, mist);
        Rect copy{b.x + 12, b.y + 60, b.w - 24, 36};
        button({Action::CopyPoint, copy}, false, true);
        p.label(copy, ui.copied > 0 ? "Coordinates copied" : "Copy coordinates", 14,
                ui.copied > 0 ? lime : white);
        Rect go{b.x + 12, b.y + 103, 128, 36};
        button({Action::FlyHere, go}, true);
        p.label(go, "Fly closer", 14, lime);
        go.x += 136;
        button({Action::GroundHere, go}, false, true);
        p.label(go, "Ground view", 14, white);
        return;
    }
    const float w = ui.panel == Panel::Environment ? 376 : ui.panel == Panel::Tours ? 466 : 542;
    Rect b{width - margin - 68 - w, top(), w, 386};
    p.card(b);
    ui.add({Action::PanelBody, b});
    close({b.right() - 44, b.y + 10, 33, 33});
    switch (ui.panel) {
    case Panel::Environment:
        environment(b);
        break;
    case Panel::Tours:
        tours(b);
        break;
    case Panel::Help:
        help(b);
        break;
    default:
        break;
    }
}

void View::environment(Rect b) {
    auto& env = ui.env;
    const float x = b.x + 20, y = b.y, w = b.w - 40;
    p.text(x, y + 32, "Time & weather", 18, white);
    const auto current = flight.scriptedSky ? flight.sky.closest() : flight.sky.to;
    auto status = flight.observations ? s.station : weatherTitle(int(current));
    if (!s.clouds)
        status = "Clouds off";
    if (measure(status, 12) > 145)
        p.fit(b.right() - 200, y + 31, status, 145, 12, mist);
    else
        p.right(b.right() - 55, y + 31, status, 12, mist);
    constexpr Text tabs[] = {"Time", "Weather", "Wind & sea"};
    Rect bar{x - 4, y + 50, w + 8, 39};
    p.rounded(bar, 10, slate);
    for (int i = 0; i < 3; i++) {
        float step = (bar.w - 4) / 3;
        Rect tab{bar.x + 3 + step * i, bar.y + 3, step - 2, bar.h - 6};
        bool active = ui.envTab == i;
        bool hot = button({Action::EnvTab, tab, i}, active);
        p.label(tab, tabs[i], 14, active ? lime : hot ? white : mist);
    }
    if (ui.envTab == 0) {
        p.text(x, y + 121, "Local solar time", 13, mist);
        p.text(x, y + 162, solarTime(s.localHour), 35, white);
        for (int i = -1; i <= 1; ++i) {
            Rect r{x + w - 95 + i * 51, y + 125, 44, 40};
            button({i ? Action::TimeStep : Action::Cycle, r, i,
                    i < 0          ? "15 minutes earlier"
                    : i > 0        ? "15 minutes later"
                    : flight.cycle ? "Pause time  (T)"
                                   : "Play a day  (T)"},
                   !i, true);
            icon(p,
                 i < 0          ? Icon::Prev
                 : i > 0        ? Icon::Next
                 : flight.cycle ? Icon::Pause
                                : Icon::Play,
                 r.cx(), r.cy(), i ? white : lime);
        }
        slider({x - 8, y + 178, w + 16, 28}, Action::Clock, s.localHour / 24., true);
        for (int i = 0; i < 5; ++i) {
            float u = x + 10 + (w - 20) * i * .25f;
            p.centered(u, y + 220, format("%02d", i * 6), 12, mist);
        }
        double rise = env.sunrise(s.latitude);
        bool polar = rise <= 0. || rise >= 12.;
        const Text quick[] = {polar ? "Morning" : "Sunrise", "Noon", polar ? "Evening" : "Sunset",
                              "Midnight"};
        for (int i = 0; i < 4; ++i) {
            float step = (w + 6) * .25f;
            Rect r{x + i * step, y + 237, step - 6, 34};
            bool hot = button({Action::Daylight, r, i}, false, true);
            p.label(r, quick[i], 13, hot ? lime : white);
        }
        p.box(x, y + 291, w, 1, divider);
        p.text(x, y + 319, "Sun path", 14, mist);
        if (env.date) {
            Rect reset{x + w - 61, y + 299, 65, 28};
            button({Action::ResetDate, reset, 0, "Reset to the June solstice"});
            p.label(reset, "Reset", 12.5f, lime);
        }
        p.right(x + w - (env.date ? 66 : 0), y + 319, env.dateName(), 14, white);
        slider({x - 8, y + 328, w + 16, 28}, Action::Date, env.dateFraction());
        p.text(x, y + 371, "Jan", 12, mist);
        p.centered(x + w * .5f, y + 371, "Jul", 12, mist);
        p.right(x + w, y + 371, "Dec", 12, mist);
    } else if (ui.envTab == 1) {
        constexpr Weather order[] = {Weather::Clear,    Weather::Fair,  Weather::Cumulus, Weather::Broken,
                                     Weather::Overcast, Weather::Front, Weather::Showers, Weather::Rain,
                                     Weather::Storm,    Weather::Fog,   Weather::Snow,    Weather::Count};
        int weather = flight.observations ? int(Weather::Count)
                                          : int(flight.scriptedSky ? flight.sky.closest() : flight.sky.to);
        for (int i = 0; i < int(std::size(order)); ++i) {
            float step = (w + 6) / 3;
            int index = int(order[i]);
            Rect r{x + i % 3 * step, y + 104 + (i / 3) * 36, step - 6, 31};
            bool active = weather == index;
            bool hot = button(
                {Action::Weather, r, index, order[i] == Weather::Count ? "Nearby airport reports  (M)" : ""},
                active, true);
            p.label(r, weatherTitle(index), 13.5f, active || hot ? lime : white);
        }
        const float sw = (w - 28) * .5f;
        p.text(x, y + 273, "Cloud cover", 13, mist);
        p.right(x + sw, y + 273, format("%.0f%%", env.cloudFraction * 100.), 13, white);
        slider({x - 8, y + 281, sw + 16, 26}, Action::Cover, env.cloudFraction);
        float fx = x + sw + 28;
        p.text(fx, y + 273, "Haze", 13, mist);
        auto haze = std::sqrt(std::clamp(env.mist / 1.5, 0., 1.));
        p.right(x + w, y + 273, format("%.0f%%", haze * 100.), 13, white);
        slider({fx - 8, y + 281, sw + 16, 26}, Action::Fog, haze);
        toggle({x - 7, y + 307, sw + 14, 36}, "Clouds", s.clouds, Action::Clouds);
        toggle({fx - 7, y + 307, sw + 14, 36}, "Lightning", env.lightning, Action::Lightning);
        Rect reset{x - 5, y + 347, w + 10, 30};
        bool hot = button({Action::AtmosphereAuto, reset});
        p.label(reset, "Reset cloud cover and haze", 12.5f, hot || env.cover || env.fog ? lime : mist);
    } else {
        p.text(x, y + 127, "Wind speed", 14, mist);
        p.right(x + w, y + 128, format("%.1f m/s", env.speed), 16, white);
        slider({x - 8, y + 137, w + 16, 28}, Action::Speed, env.speedFraction(env.speed));
        p.text(x, y + 197, "Wind from", 14, mist);
        constexpr Text cardinals[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
        p.right(x + w, y + 198,
                format("%.0f%c  %s", env.direction, degree,
                       cardinals[int((env.direction + 22.5) / 45.) % 8].data()),
                16, white);
        slider({x - 8, y + 207, w + 16, 28}, Action::Direction, env.direction / 360.);
        for (int i = 0; i < 5; i++)
            p.centered(x + 4 + (w - 8) * i * .25f, y + 249, cardinals[(i * 2) % 8], 12, mist);
        Rect automatic{x, y + 269, w, 36};
        bool hot = button({Action::WindAuto, automatic}, !env.customWind, true);
        p.label(automatic, env.customWind ? "Use wind from weather" : "Following weather", 14,
                hot || !env.customWind ? lime : white);
        p.box(x, y + 325, w, 1, divider);
        toggle({x - 7, y + 334, w + 14, 40}, "Ocean waves", env.waves, Action::Waves);
    }
}
} // namespace frog::hud
