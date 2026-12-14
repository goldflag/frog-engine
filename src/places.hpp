#pragma once
#include "world.hpp"
#include <filesystem>
#include <string>
#include <string_view>

namespace frog {
struct Place {
    std::string name, region;
    Geo target;
};

// The viewer loads the optional local city index on the first search.
// Results and keyboard state are independent of SDL and the renderer.
class Places {
    struct Record {
        Place place;
        std::string key;
    };
    std::filesystem::path file;
    std::vector<Record> records;
    std::string query;
    std::vector<Place> matches;
    int selected{};
    void refresh();

  public:
    explicit Places(std::filesystem::path data);
    void edit(std::string_view input);
    void append(std::string_view input);
    void erase();
    void step(int delta);
    std::string_view text() const { return query; }
    std::span<const Place> results() const { return matches; }
    int index() const { return selected; }
    const Place* current() const { return matches.empty() ? nullptr : &matches[selected]; }
};
} // namespace frog
