#pragma once
#include "weather.hpp"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace frog {
struct Observation {
    std::string station;
    std::chrono::sys_seconds time{};
    Geo at{};
    Vec3 position{};
    Weather description{};
    WeatherState state{};
    std::optional<float> temperature;
    float gust{};
};

using ObservationSet = std::vector<Observation>;
// Decoded fields in the Aviation Weather Center's worldwide METAR CSV.
// A recorded snapshot can be replayed irrespective of wall clock time.
ObservationSet readObservations(std::span<const uint8_t> bytes);
const Observation* nearestObservation(std::span<const Observation> reports, Geo at,
                                      std::string_view previous = {});

// A single optional source. Never sends camera coordinates. Windowed
// rendering polls it, while offline captures wait for one fixed snapshot.
struct Flight;
class WeatherFeed {
    struct Impl;
    std::unique_ptr<Impl> impl;
  public:
    WeatherFeed(std::filesystem::path cache, std::filesystem::path file, bool online);
    ~WeatherFeed();
    void update(bool capture);
    void track(Flight&, bool capture);
    std::string_view label() const;
    const Observation* current() const;
    const ObservationSet& reports() const;
    bool pending() const;
    std::string_view source() const;
};

namespace weather_io {
std::vector<uint8_t> download(const std::atomic_bool& cancelled);
bool decompress(std::span<const uint8_t> bytes, std::vector<uint8_t>& out);
}
} // namespace frog
