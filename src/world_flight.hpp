#pragma once
#include "bay_flight.hpp"
#include "weather.hpp"

namespace frog {
inline constexpr int firstCityView=10, frontView=14, worldView=15, coastView=16;
inline constexpr double worldFlightSeconds=268.;
static_assert(lastView==coastView);

struct Conditions {
    Weather from{Weather::Fair}, to{Weather::Fair};
    double fraction{};
    Float4 offset{};
    // Interrupted keyboard transitions continue from the actual current
    // atmosphere, including wind, instead of snapping to a nearby preset.
    std::optional<WeatherState> start, observation;
    Weather closest() const { return fraction < .5 ? from : to; }
    void apply(Frame&,double seconds) const;
};

// The complete shot can be evaluated at an arbitrary instant. Prefetch uses
// the destination camera on long crossings, independently of the rendered eye.
struct WorldShot {
    Camera camera;
    Conditions sky;
    double hour; // solar hour at the reference meridian
    std::optional<Camera> prefetch;
};
WorldShot worldFlight(int view,double seconds);
std::span<const Chapter> chapters(int view);
double chapterTime(int view,double seconds);
} // namespace frog
