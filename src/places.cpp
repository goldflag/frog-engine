#include "places.hpp"
#include "landmarks.hpp"
#include <algorithm>
#include <fstream>
#include <cstdlib>
#include <sstream>

namespace frog {
namespace {
constexpr int resultCount = 5;
constexpr double cityAltitude = 24000.;
std::string keyOf(std::string_view text) {
    std::string key;
    for (char c : text) {
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
            key.push_back(c);
    }
    return key;
}
bool valid(Geo g) {
    return std::abs(g.lat) <= 90 && std::abs(g.lon) <= 180;
}

// Accept decimal "lat, lon" and "lat lon" copied from a map.
std::optional<Geo> point(std::string_view input) {
    if (std::count(input.begin(), input.end(), ',') > 1)
        return {};
    std::istringstream in{std::string(input)};
    in.imbue(std::locale::classic());
    Geo at{0, 0, cityAltitude};
    if (!(in >> at.lat) || (in.peek() != ' ' && in.peek() != ','))
        return {};
    in >> std::ws;
    if (in.peek() == ',')
        in.get();
    if (!(in >> at.lon) || !valid(at))
        return {};
    in >> std::ws;
    if (!in.eof())
        return {};
    return at;
}

std::string latinInput(std::string_view input) {
    // The small HUD atlas covers printable ASCII. Fold common accented
    // characters in pasted city names to the same spelling as nameascii.
    std::string text;
    for (size_t i = 0; i < input.size() && text.size() < 64; ++i) {
        auto c = static_cast<unsigned char>(input[i]);
        if (c >= 32 && c < 127)
            text += char(c);
        else if (c == '\t')
            text += ' ';
        else if (c == 0xc3 && i + 1 < input.size()) {
            constexpr std::string_view latin =
                "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
            static_assert(latin.size() == 64);
            auto next = static_cast<unsigned char>(input[++i]);
            if (next >= 128 && next < 192)
                text.push_back(latin[next - 128]);
        }
    }
    return text;
}
} // namespace
Places::Places(std::filesystem::path data) : file(std::move(data) / "places.tsv") {
}

void Places::edit(std::string_view input) {
    query = latinInput(input);
    refresh();
}
void Places::append(std::string_view input) {
    query += latinInput(input).substr(0, 64 - query.size());
    refresh();
}
void Places::erase() {
    if (!query.empty()) {
        query.pop_back();
        refresh();
    }
}
void Places::step(int delta) {
    int count = int(matches.size());
    if (count)
        selected = (selected + delta % count + count) % count;
}
void Places::refresh() {
    selected = 0;
    matches.clear();
    if (auto at = point(query)) {
        matches.push_back({"Coordinates", "Decimal degrees", *at});
        return;
    }
    if (records.empty()) {
        auto add = [&](Place place) {
            auto key = keyOf(place.name) + " " + keyOf(place.region);
            records.push_back({std::move(place), std::move(key)});
        };
        add({"Eiger", "Switzerland", {46.5775, 8.005, 12400}});
        auto pins = landmarkPins();
        auto addPin = [&](LandmarkPin pin) { add({std::string(pin.name), "San Francisco", pin.target}); };
        addPin(pins.front());
        add({"Lake Como", "Italy", {45.988, 9.261, 19900}});
        add({"Mount Fuji", "Japan", {35.361, 138.727, 18500}});
        add({"Grand Canyon", "United States", {36.1, -112.11, 20700}});
        add({"Mount Everest", "Nepal / Tibet", {27.988, 86.925, 24000}});
        add({"Financial District", "San Francisco", {37.793, -122.401, 1900}});
        add({"Golden Gate Park", "San Francisco", {37.7695, -122.477, 3000}});
        for (size_t i = 1; i < pins.size(); ++i)
            addPin(pins[i]);
        std::ifstream source(file);
        std::string line;
        while (std::getline(source, line)) {
            if (line.empty() || line.size() > 300)
                continue;
            // Parse the two fixed decimal fields directly. Constructing a
            // locale-aware string stream per row stalls the first keypress.
            const char* start = line.c_str();
            char* end = nullptr;
            Place p{};
            p.target.alt = cityAltitude;
            p.target.lat = std::strtod(start, &end);
            if (end == start || *end != '\t')
                continue;
            start = end + 1;
            p.target.lon = std::strtod(start, &end);
            if (end == start || *end != '\t' || !valid(p.target))
                continue;
            std::string_view labels(end + 1);
            if (labels.ends_with('\r'))
                labels.remove_suffix(1);
            auto sep = labels.find('\t');
            if (sep == labels.npos || sep == 0 || sep + 1 == labels.size())
                continue;
            p.name = labels.substr(0, sep);
            p.region = labels.substr(sep + 1);
            if (p.name != latinInput(p.name) || p.region != latinInput(p.region))
                continue;
            add(std::move(p));
        }
    }
    auto comma = query.find(',');
    auto prefix = keyOf(query.substr(0, comma));
    auto region = comma == query.npos ? std::string() : keyOf(query.substr(comma + 1));
    if (!query.empty() && prefix.empty() && region.empty() && query.find_first_not_of(' ') != query.npos)
        return;
    // The index is preordered by population. A complete match wins over
    // a prefix, which wins over a substring or a country name.
    for (int rank = 0; rank < 4 && matches.size() < resultCount; ++rank) {
        for (const auto& record : records) {
            auto text = std::string_view(record.key);
            auto country = text.substr(text.find(' ') + 1);
            auto name = text.substr(0, text.find(' '));
            if (!region.empty() && country.find(region) == text.npos)
                continue;
            int score =
                prefix.empty() || prefix == name || (name.starts_with("mount") && name.substr(5) == prefix)
                    ? 0
                : name.starts_with(prefix)       ? 1
                : name.find(prefix) != text.npos ? 2
                : country.starts_with(prefix)    ? 3
                                                 : 4;
            if (score == rank) {
                matches.push_back(record.place);
                if (matches.size() >= resultCount)
                    break;
            }
        }
    }
}
} // namespace frog
