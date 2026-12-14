#pragma once
#include "world.hpp"
#include <string_view>

namespace frog {
enum class Weather { Clear, Fair, Broken, Overcast, Rain, Storm, Fog, Snow, Cumulus, Front, Showers, Count };

std::string_view weatherName(Weather);

// Aviation convention: direction of origin clockwise from true north.
struct Wind {
    float east, south;
    static Wind from(double degrees, double metresPerSecond);
    void apply(Frame&) const;
};

struct WeatherState {
    Float4 layer, wind;
    float snowfall{}, thunder{};
    Float4 scud{};
};
// Keep the advection phase independent of changing atmospheric conditions.
WeatherState weatherState(Weather);
WeatherState weatherState(const Frame&);
void applyWeather(Frame&, const WeatherState&, double seconds);
void applyWeather(Frame&, Weather, double seconds);
void stormLight(Frame&,double seconds);

// A stroke is built in the local east/up/south basis, with MSL heights.
// Each endpoint carries a relative current in w.
struct LightningSegment {
    Float4 start, end;
};
inline constexpr size_t maxLightningSegments = 2048;
unsigned lightningPath(Frame&, std::span<LightningSegment>);
} // namespace frog
