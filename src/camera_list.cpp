#include "camera_list.hpp"
#include <algorithm>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace frog {
std::vector<CameraInput> readCameras(std::istream& source) {
    constexpr std::string_view header =
        "lat_deg,lon_deg,height_m,reference,yaw_deg,pitch_deg,vfov_deg,hour,world_s,weather";
    std::string row;
    auto next = [&] {
        if (!std::getline(source, row))
            return false;
        if (!row.empty() && row.back() == '\r')
            row.pop_back();
        return true;
    };
    next();
    constexpr std::string_view windFields = ",wind_from_deg,wind_mps";
    const bool windy = row.ends_with(windFields);
    if (windy)
        row.resize(row.size() - windFields.size());
    const bool dated = row == std::string(header) + ",date";
    if (!dated && row != header)
        throw std::runtime_error("Camera list needs header " + std::string(header) +
                                 " with optional ,date and ,wind_from_deg,wind_mps");
    std::vector<CameraInput> result;
    int line = 1;
    while (next()) {
        if (line == std::numeric_limits<int>::max())
            throw std::runtime_error("Too many camera rows");
        ++line;
        if (row.empty())
            continue;
        auto invalid = [&] { throw std::runtime_error("Invalid camera at CSV line " + std::to_string(line)); };
        if (std::count(row.begin(), row.end(), ',') != (dated ? 10 : 9) + (windy ? 2 : 0))
            invalid();
        std::istringstream input(row);
        auto field = [&] {
            std::string text;
            if (!std::getline(input,text,',') || text.empty())
                invalid();
            return text;
        };
        auto number = [&](double low,double high) {
            std::istringstream value(field());
            value.imbue(std::locale::classic());
            double n;
            if (!(value >> n) || !value.eof() || !std::isfinite(n) || n<low || n>high)
                invalid();
            return n;
        };
        CameraInput shot;
        const double lat=number(-90.,90.), lon=number(-180.,180.);
        const double alt=number(-1000.,maxAltitude);
        const auto reference=field();
        if (reference == "agl") {
            if (alt<.8 || alt>1000.)
                invalid();
            shot.groundHeight=alt;
        } else if (reference!="msl")
            invalid();
        shot.camera.eye=position(lat,lon,alt);
        shot.camera.yaw=std::remainder(number(-1e9,1e9),360.)*rad;
        shot.camera.pitch=number(-90.,90.)*rad;
        shot.camera.fov=number(6.,100.)*rad;
        shot.hour=number(0.,24.);
        shot.seconds=number(-1e9,1e9);
        auto weather=field();
        int i=0;
        for (;i<int(Weather::Count);++i)
            if (weather==weatherName(Weather(i)))
                break;
        if (i==int(Weather::Count))
            invalid();
        shot.weather=Weather(i);
        if (dated) {
            try {
                shot.track = calendarDate(field());
            } catch (const std::runtime_error&) {
                invalid();
            }
        }
        if (windy) {
            double bearing=number(0.,360.);
            shot.wind=Wind::from(bearing,number(0.,120.));
        }
        result.push_back(shot);
    }
    if (source.bad() || result.empty())
        throw std::runtime_error("No complete camera list");
    return result;
}
} // namespace frog
