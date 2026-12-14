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

// The viewer loads the optional local city index on first search or map view.
// Results and keyboard state are independent of SDL and the renderer.
class Places {
    friend class MapLabels;
    // Keep the projection pass compact. Indices survive growth while loading
    // the search table, and normals avoid thousands of trig calls each frame.
    struct Site {
        Vec3 normal;
        size_t record;
    };
    struct Record {
        Place place;
        std::string key;
    };
    std::filesystem::path file;
    std::vector<Record> records;
    std::vector<Site> cities, sights;
    std::string query;
    size_t caret{}, mark{};
    std::vector<Place> matches;
    int selected{};
    void load();
    void refresh();

  public:
    explicit Places(std::filesystem::path data);
    void edit(std::string_view input);
    void append(std::string_view input);
    void erase(bool forward = false);
    void move(int index, bool extend = false);
    size_t cursor() const { return caret; }
    size_t anchor() const { return mark; }
    std::string_view selection() const;
    void step(int delta);
    std::string_view text() const { return query; }
    std::span<const Place> results() const { return matches; }
    int index() const { return selected; }
    const Place* current() const { return matches.empty() ? nullptr : &matches[selected]; }
};
} // namespace frog
