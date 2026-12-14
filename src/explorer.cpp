#include "explorer.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace frog {
bool Control::slider() const {
    return action == Action::Clock || action == Action::Speed || action == Action::Direction ||
           action == Action::Date || action == Action::Cover || action == Action::Fog;
}

float Control::fraction(float x) const {
    // The hit target extends one knob radius beyond each end of the track.
    return std::clamp((x - bounds.x - 8.f) / (bounds.w - 16.f), 0.f, 1.f);
}

void Explorer::begin(float logicalWidth, float logicalHeight) {
    width = logicalWidth;
    height = logicalHeight;
    auto next = hit(mouseX, mouseY);
    if (!next.matches(hover))
        hoverTime = 0;
    hover = next;
    controls.clear();
}

Control Explorer::hit(float x, float y) const {
    for (auto i = controls.rbegin(); i != controls.rend(); ++i)
        if (i->bounds.contains(x, y))
            return *i;
    return {};
}

bool Explorer::add(Control control) {
    controls.push_back(control);
    return over(control);
}
int Explorer::textPosition(float x) const {
    int end = int(places.text().size());
    int i = 0;
    while (i < end && x > (cursorX[i] + cursorX[i + 1]) * .5f)
        ++i;
    return i;
}

void Explorer::go(Flight& flight, const Place& p, bool keepSun) {
    destination = p;
    bool run = flight.cycle;
    double local = flight.localTime();
    flight.flyTo(p.target, !keepSun && !env.changedTime);
    // Carry a manually selected local solar hour across time zones.
    if (!keepSun && env.changedTime)
        flight.setLocalTime(local);
    flight.cycle = run;
    hint = false;
}

void Explorer::preset(Flight& flight, int view) {
    destination.reset();
    panel = Panel::None;
    hint = false;
    env.changedTime = false;
    flight.preset(view);
}

void Environment::readWind(Wind w) {
    speed = std::hypot(w.east, w.south);
    if (speed > .00001)
        direction = std::fmod(360. + std::atan2(-double(w.east), double(w.south)) / rad, 360.);
}

void Environment::setWind(Wind w) {
    readWind(w);
    customWind = true;
}

void Environment::apply(Frame& frame) {
    double t = frame.wind.w;
    Wind base{frame.wind.x, frame.wind.y};
    if (!customWind)
        readWind(base);
    // Store an absolute correction during an override, and a residual
    // relative to the evolving sky after releasing it. A timeline seek
    // starts a new integration, as does the first frame of a CLI shot.
    if (!initialized || t < lastSeconds) {
        offsetX = offsetY = 0.;
        overriding = customWind;
    }
    if (customWind || overriding) {
        Wind desired = customWind ? Wind::from(direction, std::min(120., speed)) : base;
        if (initialized && t >= lastSeconds) {
            if (!overriding) {
                offsetX += frame.advection.x + (base.east - desired.east) * t;
                offsetY += frame.advection.y + (base.south - desired.south) * t;
            } else {
                offsetX += (previous.east - desired.east) * lastSeconds;
                offsetY += (previous.south - desired.south) * lastSeconds;
            }
        }
        frame.wind.x = desired.east;
        frame.wind.y = desired.south;
        if (!customWind) {
            offsetX -= frame.advection.x;
            offsetY -= frame.advection.y;
        }
        previous = desired;
    }
    frame.advection.x = float((customWind ? 0. : frame.advection.x) + offsetX);
    frame.advection.y = float((customWind ? 0. : frame.advection.y) + offsetY);
    overriding = customWind;
    lastSeconds = t;
    initialized = true;
    if (cover) {
        // Preserve the low deck's share when thinning a layered preset.
        frame.scud.x *= std::min(1.f, float(*cover) / std::max(frame.weather.x, .01f));
        frame.weather.x = float(*cover);
        // The orbital deck uses a global image. Make an explicit adjustment
        // visible there too, with the launch profile as its neutral position.
        frame.metering.w = frame.weather.x - weatherState(Weather::Fair).layer.x;
    }
    if (fog)
        frame.weather.w = float(*fog);
    cloudFraction = frame.weather.x;
    mist = frame.weather.w;
    if (!lightning)
        frame.advection.w = 0;
}

void Environment::setTime(Flight& flight, double localHour) {
    flight.setLocalTime(localHour);
    flight.cycle = false;
    changedTime = true;
}

void Environment::play(Flight& flight) {
    bool play = !flight.cycle;
    setTime(flight, flight.localTime());
    flight.cycle = play;
}

void Environment::selectWeather(Flight& flight, int index) {
    cover.reset();
    fog.reset();
    flight.clouds = true;
    flight.observations = index == int(Weather::Count);
    if (!flight.observations)
        flight.setWeather(Weather(index), false);
}

double Environment::sunrise(double latitude) const {
    double declination = date ? date->declination : SolarTrack{}.declination;
    double cosine = -std::tan(latitude * rad) * std::tan(declination * rad);
    // Return the boundary values for polar day and polar night.
    return 12. - std::acos(std::clamp(cosine, -1., 1.)) / (15. * rad);
}

namespace {
using namespace std::chrono;
constexpr sys_days j2000{year(2000) / 1 / 1};
// Keep the undated sun on its original June track until the date is edited.
year_month_day calendar(const std::optional<SolarTrack>& track) {
    if (track)
        return j2000 + days(int(std::floor(track->epoch + .5)));
    // The undated moon and star field in frameOf uses this same epoch.
    return year(2021) / 6 / 21;
}
} // namespace

std::string Environment::dateName() const {
    if (!date)
        return "June solstice";
    auto day = calendar(date);
    constexpr const char* months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    return std::string(months[unsigned(day.month()) - 1]) + " " + std::to_string(unsigned(day.day())) + ", " +
           std::to_string(int(day.year()));
}

double Environment::dateFraction() const {
    auto day = calendar(date);
    auto y = day.year();
    return double((std::chrono::sys_days(day) - std::chrono::sys_days(y / 1 / 1)).count()) /
           (y.is_leap() ? 365. : 364.);
}

void Environment::setDate(double fraction) {
    using namespace std::chrono;
    auto y = calendar(date).year();
    double first = double((sys_days(y / 1 / 1) - j2000).count());
    date = solarTrack(first + std::round(fraction * (y.is_leap() ? 365. : 364.)));
}

double Environment::speedFraction(double value) {
    return std::sqrt(value / 120.);
}

void Environment::scrub(Flight& flight, const Control& c, float x) {
    double u = c.fraction(x);
    switch (c.action) {
    case Action::Clock:
        setTime(flight, std::min(1439., std::round(u * 1440.)) / 60.);
        break;
    case Action::Date:
        setDate(u);
        break;
    case Action::Speed:
        speed = std::round(1200. * u * u) / 10.;
        customWind = true;
        break;
    case Action::Direction:
        direction = std::round(360. * u);
        customWind = true;
        break;
    case Action::Cover:
        cover = u;
        flight.clouds = true;
        break;
    case Action::Fog:
        fog = 1.5 * u * u;
        flight.clouds = true;
        break;
    default:
        break;
    }
}
} // namespace frog
