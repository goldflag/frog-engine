#include "hud_painter.hpp"
#include "tiles.hpp"

namespace frog::hud {
// The analytical globe can display tile imagery well before the mesh fades in.
// Keep notices visible even when rendering a clean export.
int attribution(Painter& p, float width, float height, const HudStats& s) {
    constexpr Text sources = "NASA Earth Observatory   /   SRTM15+ / GMT   /   Solar System Scope";
    constexpr Text ocean = "ESA Ocean Colour CCI v6.0";
    std::string earth(sources);
    if (s.oceanColour) {
        std::string combined = earth + "   /   " + std::string(ocean);
        if (measure(combined, 11.5f, 0) <= width - 28)
            earth = std::move(combined);
    }
    constexpr Text imagery = "EOxCloudless https://cloudless.eox.at by EOX IT Services GmbH";
    const Text sentinel = (s.coastalSurvey || s.opticalDepth)
                              ? "(Contains modified Copernicus Sentinel data 2016, 2017, 2025)"
                              : "(Contains modified Copernicus Sentinel data 2016 & 2017)";
    constexpr Text swiss = "SWISSIMAGE + terrain (c) swisstopo / Mapterhorn";
    const Text tiles = s.coastalSurvey  ? "Terrain Tiles / Mapzen   /   NOAA CUDEM"
                       : s.opticalDepth ? "Terrain Tiles / Mapzen   /   Copernicus DEM"
                                        : "Terrain Tiles / Mapzen";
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
    if (s.oceanColour && earth == sources)
        row(ocean);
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
    if (s.usSurvey || s.nycSurvey) {
        Text federal = s.bay ? "Mapterhorn" : "USDA NAIP / USGS 3DEP / Mapterhorn";
        Text local = s.nycSurvey ? "(c) City of New York / NYC OTI" : Text{};
        if (!row(federal, local)) {
            row(federal);
            row(local);
        }
    }
    bool creditRadiance = s.radiance;
    constexpr Text vnl = "Source: EOG, Colorado School of Mines.";
    if (!s.bay && (s.vectorTiles || s.nightRoads)) {
        constexpr Text map = "OpenFreeMap / (c) OpenMapTiles";
        constexpr Text osm = "(c) OpenStreetMap contributors";
        if (creditRadiance && row(map, osm, vnl))
            creditRadiance = false;
        else if (!row(map, osm)) {
            row(map);
            row(osm);
        }
    }
    if (creditRadiance)
        row(vnl);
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
        !s.debug) {
        p.right(x, y, "OFFLINE    REGIONAL MAP", 11.5f, mist, .48f);
        return;
    }
    if (!s.wanted && s.debug != 3)
        return;
    if (!s.streaming) {
        p.right(x, y, "STREAMING OFF", 11, mist, .75f);
        return;
    }
    const char* mode = s.online ? "ONLINE" : "OFFLINE";
    const auto status = s.wanted ? format("%s    %d/%d TILES", mode, s.matched, s.wanted)
                                 : format("%s    BASE MAP", mode);
    p.right(x, y, status + (s.zoom && !s.surveysWanted ? format("    Z%d", s.zoom) : ""), 11.5f, mist, .48f);
    if (s.surveysWanted) {
        auto level = [](int z) { return z ? format("Z%d", z) : "--"; };
        y += 18;
        p.right(x, y, "LOADED    AERIAL " + level(s.photoZoom) + "    ELEVATION " + level(s.elevationZoom),
                11.5f, white, .36f);
    }
    if (s.clouds && !s.weather.empty()) {
        auto name = std::string(s.weather);
        for (auto& c : name)
            if (c >= 'a' && c <= 'z')
                c = char(c - 'a' + 'A');
        if (!s.station.empty()) {
            name += "    ";
            name += s.station;
        } else if (s.vectorTiles)
            name += format("    %u CITY TILES", s.vectorTiles);
        p.right(x, y + (s.debug == 3 ? 36 : 18), name, 11.5f, mist, .48f);
        if (s.vectorTiles && s.debug == 3)
            p.right(x, y + 54, format("%u BUILDINGS    %u TREES", s.buildings, s.trees), 11.5f, mist, .36f);
    }
    if (s.debug == 3) {
        p.right(x, y + 18,
                format("CACHE %d/%d    QUEUE %d    UP %d    ERR %llu", s.resident, totalSlots, s.queued,
                       s.uploads, static_cast<unsigned long long>(s.failures)),
                compact ? 10.5f : 11.5f, mist, .36f);
    }
}

Text viewName(int index) {
    constexpr Text names[] = {"San Francisco", "Eiger",      "Aletsch Glacier",  "Stratosphere",
                              "Alpine sunset", "Earth",      "Dive to the Alps", "Lakes to Milan",
                              "Night lights",  "Mount Fuji", "Manhattan",        "London",
                              "Paris",         "Tokyo",      "Alps to Milan",    "World tour",
                              "Na Pali Coast"};
    static_assert(std::size(names) == lastView + 1);
    return index >= 0 && index <= lastView ? names[index] : Text{};
}

Text weatherTitle(int index) {
    constexpr Text names[] = {"Clear", "Fair", "Broken",  "Overcast", "Rain",    "Storm",
                              "Fog",   "Snow", "Cumulus", "Front",    "Showers", "Airport"};
    static_assert(std::size(names) == int(Weather::Count) + 1);
    return names[index];
}

void View::header() {
    const float right = width - margin;
    Rect time{right - 236, margin, 236, 46};
    Rect tour{time.x - 115, margin, 105, 46};
    Rect box{margin, margin, std::min(372.f, tour.x - margin - 12), 46};
    bool open = ui.searching();
    bool focused = ui.add({Action::Search, box});
    p.card(box, 14);
    if (open || focused) {
        p.rounded(box.inset(1), 13, open ? lime : divider);
        p.rounded(box.inset(2), 12, ink);
    }
    icon(p, Icon::Search, box.x + 24, box.cy(), open ? lime : white);
    const float left = box.x + 46, base = box.cy() + 5.5f;
    Text query = open ? ui.places.text() : Text{};
    if (!query.empty()) {
        // Keep the insertion point visible without drawing partial glyphs
        // under either the magnifier or clear button.
        size_t first = 0, end = query.size(), cursor = ui.places.cursor();
        float available = box.w - 94;
        while (first < cursor && measure(query.substr(first, cursor - first), 15) > available)
            ++first;
        while (end > cursor && measure(query.substr(first, end - first), 15) > available)
            --end;
        float x = left;
        for (size_t i = 0; i <= query.size(); ++i) {
            ui.cursorX[i] = x;
            if (i >= first && i < end)
                x += advance(query[i]) * 15.f / 42.f;
        }
        float a = ui.cursorX[ui.places.anchor()], b = ui.cursorX[cursor];
        if (a != b)
            p.rounded({std::min(a, b) - 1, base - 16, std::abs(a - b) + 2, 21}, 3, {.06f, .18f, .245f, 1});
        p.text(left, base, query.substr(first, end - first), 15, white);
    } else if (!open && s.destination)
        p.fit(left, base, s.destination->name, box.w - 100, 15, white);
    else
        p.text(left + (open ? 4 : 0), base, box.w > 332 ? "Search places or coordinates" : "Search places",
               15, mist);
    if (open) {
        if (query.empty())
            ui.cursorX[0] = left;
        if (ui.places.selection().empty())
            p.box(ui.cursorX[ui.places.cursor()], base - 14, 1.5f, 18, lime);
        Rect exit{box.right() - 39, box.cy() - 16, 32, 32};
        if (query.empty())
            close(exit);
        else {
            button({Action::ClearSearch, exit, 0, "Clear search"});
            icon(p, Icon::Close, exit.cx(), exit.cy());
        }
    } else
        key({box.right() - 36, box.cy() - 11, 23, 22}, "F");
    bool selected = ui.panel == Panel::Tours;
    p.card(tour);
    ui.add({Action::Tours, tour});
    bool hot = button({Action::Tours, tour.inset(4)}, selected);
    icon(p, Icon::Tours, tour.x + 25, tour.cy(), selected || hot ? lime : white);
    p.text(tour.x + 45, tour.cy() + 5, "Tours", 15, selected ? lime : white);

    selected = ui.panel == Panel::Environment;
    p.card(time);
    ui.add({Action::Environment, time});
    button({Action::Environment, time.inset(4)}, selected);
    double sunrise = ui.env.sunrise(s.latitude);
    bool day = s.localHour >= sunrise && s.localHour < 24. - sunrise;
    icon(p, day ? Icon::Sun : Icon::Moon, time.x + 24, time.cy(), day ? Color{1, .68f, .215f, 1} : mist);
    p.text(time.x + 44, time.cy() + 5, "Time & weather", 14.5f, white);
    p.right(time.right() - 36, time.cy() + 5, solarTime(s.localHour), 14,
            selected || flight.cycle ? lime : mist);
    icon(p, Icon::Chevron, time.right() - 18, time.cy(), mist);
    if (open)
        search({box.x, top(), box.w, 0});
}

void View::dock() {
    const float x = width - margin - 48;
    Rect group{x, bottom - 140, 48, 140};
    p.card(group);
    ui.add({Action::PanelBody, group});
    Rect labelsBox{x + 4, group.y + 4, 40, 42};
    bool hot = button({Action::Labels, labelsBox, 0, ui.labels ? "Hide place names" : "Show place names"});
    icon(p, Icon::Layers, labelsBox.cx(), labelsBox.cy(), ui.labels ? lime : hot ? white : mist);
    p.box(x + 10, group.y + 47, 28, 1, divider);
    Rect home{x + 4, group.y + 49, 40, 42};
    button({Action::Home, home, 0, "Return to Earth  (Home)"});
    icon(p, Icon::Home, home.cx(), home.cy());
    p.box(x + 10, group.y + 92, 28, 1, divider);
    Rect helpBox{x + 4, group.y + 94, 40, 42};
    button({Action::Help, helpBox, 0, "Navigation help  (H)"}, ui.panel == Panel::Help);
    icon(p, Icon::Help, helpBox.cx(), helpBox.cy());
    Rect zoom{x, group.y - 106, 48, 96};
    p.card(zoom);
    ui.add({Action::PanelBody, zoom});
    for (int i = 0; i < 2; ++i) {
        Rect b{x + 4, zoom.y + 4 + i * 45, 40, 43};
        button({Action::Zoom, b, 1 - 2 * i, i ? "Zoom out  (-)" : "Zoom in  (+)"});
        icon(p, i ? Icon::Minus : Icon::Plus, b.cx(), b.cy());
    }
    p.box(x + 10, zoom.cy(), 28, 1, divider);
    Rect tilt{x, zoom.y - 56, 48, 46};
    p.card(tilt);
    ui.add({Action::Tilt, tilt});
    bool flat = flight.mapTilt() <= 1;
    hot = button({Action::Tilt, tilt.inset(4), 0, flat ? "Tilt into 3D" : "Look straight down  (U)"});
    p.label(tilt, flat ? "3D" : "2D", 15.5f, hot ? lime : white);

    Rect compass{x - 3, tilt.y - 66, 54, 54};
    hot = ui.add({Action::Compass, compass, 0, "Drag to rotate    Click for north  (N)"});
    p.card(compass, 27);
    float cx = compass.cx(), cy = compass.cy();
    double angle = flight.cam.yaw;
    float a = -float(std::sin(angle)), b = -float(std::cos(angle));
    p.centered(cx + 18 * a, cy + 18 * b + 3.5f, "N", 10, hot ? lime : white);
    for (int k : {-1, 1})
        p.triangle(cx + 4.7f * b, cy - 4.7f * a, cx - 4.7f * b, cy + 4.7f * a, cx + 12 * k * a,
                   cy + 12 * k * b, k > 0 ? coral : mist);
    p.disc(cx, cy, 2.4f, ink);
}

void View::tourBar() {
    if (s.globe && !s.traveling)
        return;
    bool tour = (s.autoplay || s.paused) && !s.traveling;
    bool chaptersAvailable = tour && !chapters(s.view).empty();
    float w = s.traveling ? 294 : tour ? (chaptersAvailable ? 445 : 362) : 322;
    Rect b{width * .5f - w * .5f, bottom - 52, w, 52};
    p.card(b);
    ui.add({Action::PanelBody, b});
    if (s.traveling) {
        p.fit(b.x + 17, b.cy() + 5, s.destination ? "Flying to " + s.destination->name : "Returning to Earth",
              w - 113, 14, white);
        Rect stop{b.right() - 84, b.y + 8, 76, 36};
        button({Action::Stop, stop, 0, "Stop here  (Space)"}, false, true);
        icon(p, Icon::Stop, stop.x + 17, stop.cy(), mist);
        p.text(stop.x + 33, stop.cy() + 5, "Stop", 14, white);
        return;
    }
    Rect back{b.x + 8, b.y + 8, 85, 36};
    button({Action::Back, back, 0, "Explore the map from here"}, true);
    icon(p, Icon::Return, back.x + 18, back.cy(), lime);
    p.text(back.x + 36, back.cy() + 5, "Map", 14, lime);
    float x = back.right() + 15;
    if (!tour) {
        Text name = s.walking ? "Ground view" : s.orbit ? "Orbit" : "Free flight";
        if (!s.target.empty())
            name = s.target;
        p.fit(x, b.y + 22, name, b.right() - x - 12, 14, white);
        auto sub = s.walking           ? "WASD to walk"
                   : !s.target.empty() ? format("%.1f m MSL", s.targetM)
                   : s.orbit           ? "Drag to rotate"
                                       : "WASD to move";
        p.text(x, b.y + 40, sub, 12, mist);
        return;
    }
    auto time = chapterTime(s.view, s.tourSeconds);
    Text title = viewName(s.view);
    for (auto chapter : chapters(s.view))
        if (time >= chapter.second)
            title = chapter.name;
    p.fit(x, b.y + 22, title, 192, 14, white);
    int seconds = int(std::fmod(time, 3600.));
    float end = p.text(x, b.y + 40, format("%02d:%02d", seconds / 60, seconds % 60), 12, mist);
    p.text(end + 10, b.y + 40, s.paused ? "Paused" : viewName(s.view), 12, mist);
    for (int i = -1; i <= 1; ++i) {
        if (i && !chaptersAvailable)
            continue;
        float cx = b.right() - (chaptersAvailable ? 69 : 28) + 41 * i;
        Rect action{cx - 18, b.y + 8, 36, 36};
        button({i ? Action::Chapter : Action::Pause, action, i,
                i < 0      ? "Previous chapter"
                : i > 0    ? "Next chapter"
                : s.paused ? "Play  (Space)"
                           : "Pause  (Space)"},
               false, !i);
        icon(p,
             i < 0      ? Icon::Prev
             : i > 0    ? Icon::Next
             : s.paused ? Icon::Play
                        : Icon::Pause,
             cx, action.cy());
    }
}
void View::footer() {
    p.halo = true;
    auto altitude =
        s.altitudeM >= 10000 ? format("%.0f km", s.altitudeM * .001) : format("%.0f m", s.altitudeM);
    bool bar = !s.globe || s.traveling;
    bool brief = bar && width < 1090;
    float y = bottom - 23;
    p.quad(margin - 2, y - 19, 38, 38, lime, lime, 1, 385, 126, 126);
    float x = margin + 45;
    if (!brief) {
        auto info = p.text(x, y - 4, "FROG ENGINE", 14, white, 1.25f);
        p.text(info + 15, y - 4, altitude, 13, mist);
        if (!s.globe && width > 1240)
            p.text(info + 95, y - 4, format("%.0f m/s", s.speedMps), 13, mist);
        const auto position =
            format("%.4f%c %c    %.4f%c %c", std::abs(s.latitude), degree, s.latitude < 0 ? 'S' : 'N',
                   std::abs(s.longitude), degree, s.longitude < 0 ? 'W' : 'E');
        p.text(x, y + 16, position, 12.5f, mist);
        Text mode =
            s.debug == 1   ? "Mesh levels"
            : s.debug == 2 ? "Bare terrain"
            : s.debug == 3 ? "Tile levels"
            : !s.clouds    ? "Clouds off"
            : s.destination && !s.online && !s.traveling && s.altitudeM > s.destination->target.alt * 1.01
                ? "Offline regional map"
                : "";
        if (!mode.empty())
            p.text(margin, y - 37, mode, 13, lime);
    }
    if (s.globe && !s.traveling && width >= 1040 && ui.hint) {
        p.halo = false;
        Rect b{width * .5f - 214, bottom - 41, 428, 40};
        p.card(b, 20);
        p.label(b, "Drag to move      Scroll to zoom      Shift + drag to tilt", 14, white);
    } else if (s.globe && !s.traveling && width >= 880 && s.altitudeM < 2000000.) {
        // Horizontal scale at the centre of the viewport, measured on the
        // surface. No building picks or GPU readback in the HUD path.
        auto at = Orbit::pick(flight.cam, flight.terrain, 0, 0, width / height, false);
        if (at && at->range > 0.) {
            double mpp = 2. * at->range * std::tan(flight.cam.fov * .5) / height;
            double upper = mpp * 130.;
            double power = std::pow(10., std::floor(std::log10(upper)));
            double d = power * (upper >= 5 * power ? 5. : upper >= 2 * power ? 2. : 1.);
            float length = float(d / mpp);
            float x = width - margin - 87;
            p.right(x, bottom - 16, d >= 1000 ? format("%.0f km", d * .001) : format("%.0f m", d), 12.5f,
                    white);
            p.box(x - length - 1, bottom - 8, length + 2, 4, ink);
            p.box(x - length, bottom - 7, length, 2, white);
            for (float edge : {x - length, x - 2})
                p.box(edge, bottom - 12, 2, 6, white);
        }
    }
    p.halo = false;
    if (ui.stats && ui.panel == Panel::None) {
        float rows = s.debug == 3 ? 147.f : s.wanted ? 111.f : 62.f;
        Rect b{margin, top(), 372, rows + (s.surveysWanted ? 18.f : 0.f)};
        p.card(b);
        ui.add({Action::PanelBody, b});
        performance(p, s, b.right() - 17, b.y + 13, false);
        streaming(p, s, b.right() - 17, b.y + 73, false);
    }
}

void View::labels() {
    if (!s.globe || !ui.labels || s.traveling)
        return;
    p.halo = true;
    for (const auto& label : ui.names.project(ui.places, flight.cam, flight.terrain, width, height)) {
        Text str = label.place->name;
        const float x = std::round(label.x), y = std::round(label.y);
        float em = label.landmark ? 13.f : 14.f;
        float w = measure(str, em) + 16;
        Rect b{x - w * .5f, y - 28, w, 36};
        if (b.x < 10 || b.right() > width - 10 || b.y < 12 || b.bottom() > bottom - 66)
            continue;
        bool conflict = std::any_of(ui.controls.begin(), ui.controls.end(),
                                    [&](const Control& c) { return c.bounds.inset(-6).overlaps(b); });
        if (conflict)
            continue;
        Control c{Action::Label, b, 0, {}, label.place};
        bool hot = ui.add(c);
        if (hot)
            p.rounded({b.x, b.y, b.w, 23}, 8, ink);
        p.disc(x, y, hot ? 6.5f : 5.f, ink);
        p.disc(x, y, hot ? 5.f : 3.5f, hot || label.landmark ? lime : white);
        p.centered(x, y - 11, str, em, hot ? lime : white);
    }
    p.halo = false;
}

} // namespace frog::hud

namespace frog {
std::vector<HudVertex> makeHud(const HudStats& s, Explorer& ui, const Flight& flight) {
    if (!s.width || !s.height) {
        ui.controls.clear();
        return {};
    }
    const float w = float(s.width), h = float(s.height);
    const float requested = std::max(ui.density, std::min(w / 1440.f, h / 900.f));
    const float scale = s.creditsOnly ? std::min({w / 540.f, h / 552.f, requested})
                                      : std::min({w / 700.f, h / 620.f, requested});
    const float width = w / scale, height = h / scale;
    ui.begin(width, height);
    hud::Painter p{{}, scale};
    p.vertices.reserve(s.creditsOnly ? 2100 : ui.panel == Panel::None ? 6800 : 12500);
    if (!s.creditsOnly)
        p.quad(0, height - 152, width, 152, hud::clear, {.002f, .004f, .008f, .8f});
    int lines = hud::attribution(p, width, height, s);
    if (!s.creditsOnly) {
        float margin = width < 880 || height < 710 ? 14 : 22;
        float bottom = height - 22 - 14 * lines;
        p.halo = false;
        hud::View view{p, ui, flight, s, width, height, margin, bottom};
        view.footer();
        view.tourBar();
        view.dock();
        view.header();
        view.panel();
        view.labels();
        view.tooltip();
    }
    return std::move(p.vertices);
}
} // namespace frog
