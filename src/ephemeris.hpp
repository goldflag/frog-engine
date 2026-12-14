#pragma once
#include "world.hpp"
#include <string_view>

namespace frog {
// One track is rigid in celestial coordinates. Advancing the viewer's
// apparent solar hour rotates it about the pole without a midnight jump.
struct SolarTrack {
    double epoch{};             // days from J2000.0, sampled at noon UT for a date alone
    double declination{23.44};  // degrees north of the equator
    double rightAscension{90.}; // degrees east of the equinox
    double distance{1.};        // astronomical units
    double correction{};        // apparent minus mean solar hours
    double referenceHour{12.};  // apparent solar time at the engine meridian
    double dayOfYear{172.5};   // January 1 at 00 UTC = 1
    Vec3 direction(double hour) const;
};

SolarTrack solarTrack(double epoch);
SolarTrack calendarDate(std::string_view yyyy_mm_dd);
SolarTrack utcInstant(std::string_view iso8601);
} // namespace frog
