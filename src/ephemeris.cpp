#include "ephemeris.hpp"
#include <chrono>
#include <stdexcept>

namespace frog {
namespace {
int digits(std::string_view text) {
    int n = 0;
    for (char c : text) {
        if (c < '0' || c > '9')
            throw std::runtime_error("Expected decimal digits in date or time");
        n = n * 10 + (c - '0');
    }
    return n;
}
double noon(std::string_view text) {
    using namespace std::chrono;
    if (text.size() != 10 || text[4] != '-' || text[7] != '-')
        throw std::runtime_error("Expected a date in YYYY-MM-DD format");
    int y = digits(text.substr(0,4));
    auto date = year(y) / digits(text.substr(5,2)) / digits(text.substr(8,2));
    if (!date.ok() || y < 1800 || y > 2200)
        throw std::runtime_error("Expected a calendar date from 1800 to 2200");
    return double((sys_days(date) - sys_days(year(2000)/1/1)).count());
}
} // namespace

Vec3 SolarTrack::direction(double hour) const {
    return tangent({declination, centerLon - (hour - 12.) * 15., 0}).up;
}

SolarTrack solarTrack(double epoch) {
    // US Naval Observatory, Computing Approximate Solar Coordinates.
    // The term in the equation of time is cyclic, including at the equinox.
    double anomaly = std::remainder(357.529 + .98560028 * epoch, 360.) * rad;
    double mean = std::remainder(280.459 + .98564736 * epoch, 360.);
    double longitude = (mean + 1.915 * std::sin(anomaly) + .020 * std::sin(2. * anomaly)) * rad;
    double obliquity = (23.439 - .00000036 * epoch) * rad;
    double ra = std::atan2(std::cos(obliquity) * std::sin(longitude), std::cos(longitude)) / rad;
    double dec = std::asin(std::sin(obliquity) * std::sin(longitude)) / rad;
    double distance = 1.00014 - .01671 * std::cos(anomaly) - .00014 * std::cos(2. * anomaly);
    double equation = std::remainder(mean - ra, 360.) / 15.;
    double reference = 12. + std::remainder(epoch,1.) * 24. + centerLon / 15. + equation;
    using namespace std::chrono;
    auto date = sys_days(year(2000)/1/1) + days(int(std::floor(epoch + .5)));
    auto jan1 = sys_days(year_month_day(date).year()/1/1);
    double day = 1. + (date - jan1).count() + epoch + .5 - std::floor(epoch + .5);
    return {epoch,dec,ra,distance,equation,reference - 24. * std::floor(reference/24.),day};
}
SolarTrack calendarDate(std::string_view text) {
    return solarTrack(noon(text));
}
SolarTrack utcInstant(std::string_view text) {
    if (text.size()!=20 || text[10]!='T' || text[13]!=':' || text[16]!=':' || text[19]!='Z')
        throw std::runtime_error("Expected UTC in YYYY-MM-DDTHH:MM:SSZ format");
    int h = digits(text.substr(11,2)), m = digits(text.substr(14,2)), s = digits(text.substr(17,2));
    if (h>23 || m>59 || s>59)
        throw std::runtime_error("Invalid UTC clock time");
    return solarTrack(noon(text.substr(0,10)) + ((h-12)*3600 + m*60 + s)/86400.);
}
} // namespace frog
