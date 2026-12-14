#pragma once
#include "vector_tile.hpp"
#include <algorithm>
#include <stdexcept>

namespace frog::vector_tile {
constexpr int side = vectorGroundSide;
enum class Layer { buildings, transportation, water, waterway, cover, landuse, aeroway };

enum class Paving : uint8_t { unknown, asphalt, stone, loose };

struct Attributes {
    Layer layer;
    std::string_view kind, detail, color;
    uint64_t id{};
    float height{}, minimum{};
    bool skip{}, bridge{}, estimate{}, oneWay{};
    int layerIndex{};
    Paving paving{};
};

// All paths use north-up tile pixels. A polygon is one clockwise exterior
// followed by any counter-clockwise courtyard rings, without closing vertices.
struct Vertex {
    double x, y;
    bool operator==(const Vertex& b) const = default;
};
using Ring = std::vector<Vertex>;
struct Polygon {
    Ring vertices;
    std::vector<size_t> ends;
    std::span<const Vertex> ring(size_t i) const {
        size_t from = i == 0 ? 0 : ends[i - 1];
        return {vertices.data() + from, ends[i] - from};
    }
};
inline double cross(Vertex a, Vertex b, Vertex c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}
inline double area(std::span<const Vertex> path) {
    double sum = 0;
    for (size_t i = 2; i < path.size(); ++i)
        sum += cross(path[0], path[i - 1], path[i]);
    return sum * .5;
}

uint32_t streetRegion(Geo origin);

struct CoverageRaster {
    // Bound both wire expansion and geographic work. A tiny input can encode
    // many full-tile polygons or an adversarial outline for a triangulator.
    int64_t verticesLeft = 800000, workLeft = 32000000;
    void charge(int64_t amount) {
        workLeft -= amount;
        if (workLeft < 0)
            throw std::runtime_error("Vector tile exceeds geometry work limit");
    }
    struct Crossing {
        float x;
        int previous;
    };
    std::array<int, side * 2> heads{};
    std::vector<Crossing> crossings;
    std::vector<float> row;
    CoverageRaster() { heads.fill(-1); }

    void scan(const Polygon& polygon, auto paint) {
        // Two horizontal samples per texel with exact fractional X coverage.
        // Pair all crossings in a row to subtract islands and courtyard holes.
        int low = 2 * side, high = 0;
        crossings.clear();
        for (size_t i = 0; i < polygon.ends.size(); ++i) {
            auto ring = polygon.ring(i);
            auto p = ring.back();
            for (auto q : ring) {
                int first = std::clamp(int(std::ceil(2. * std::min(p.y, q.y) - .5)), 0, 2 * side);
                int end = std::clamp(int(std::ceil(2. * std::max(p.y, q.y) - .5)), 0, 2 * side);
                if (end > first) {
                    charge(end - first);
                    if (crossings.size() + end - first > 262144)
                        throw std::runtime_error("Vector polygon exceeds scan conversion limit");
                    low = std::min(low, first);
                    high = std::max(high, end);
                    double slope = (q.x - p.x) / (q.y - p.y);
                    double x = p.x + ((first + .5) * .5 - p.y) * slope;
                    for (int j = first; j < end; j++, x += slope * .5) {
                        int link = heads[j];
                        heads[j] = int(crossings.size());
                        crossings.push_back({float(x), link});
                    }
                }
                p = q;
            }
        }
        charge(std::max(0, high - low));
        for (int j = low; j < high; j++) {
            row.clear();
            for (int index = heads[j]; index != -1; index = crossings[index].previous)
                row.push_back(crossings[index].x);
            heads[j] = -1;
            std::sort(row.begin(), row.end());
            for (size_t k = 1; k < row.size(); k += 2) {
                float a = std::clamp(row[k - 1], 0.f, float(side)), b = std::clamp(row[k], 0.f, float(side));
                int west = int(a), east = int(std::ceil(b));
                charge(east - west);
                paint(j, west, east, a, b);
            }
        }
    }
};

struct TileBuilder : CoverageRaster {
    explicit TileBuilder(TileKey key);
    VectorTile out;
    double vertical2{}, vertical3{};
    double metresPerPixel() const { return out.span / side; }
    uint8_t waterAt(Vertex p) const {
        int x = std::clamp(int(p.x), 0, side - 1), y = std::clamp(int(p.y), 0, side - 1);
        return out.ground[(side * y + x) * 4 + 1];
    }
    // Third-order inverse Mercator in the tile's tiny angular interval.
    Point local(Vertex p) const {
        double v = p.y / side - .5;
        return {float(out.span * (p.x / side - .5)),
                float(out.span * v * (1. + v * (vertical2 + v * vertical3)))};
    }
    void polygon(const Attributes&, const Polygon&, const Building* surveyPrint = nullptr);
    void survey(std::span<const uint8_t> page);
    std::vector<uint8_t> lots;
    std::span<const uint8_t> streetCrowns;
    void finishSurveyTrees();
    bool surveyFootprint(const Polygon&, bool stamp);
    void line(const Attributes&, std::span<const Vertex>);
    void building(const Attributes&, const Polygon&, bool measured = false);
    void trimBuildings();
    void terraces();
    void finishGround(CanopyPage canopy = {});
    void finishStreets();
    struct StreetDetail {
        uint8_t layer;
        Paving paving;
        bool special; // inlaid tram rail or steps
    };
    std::vector<StreetDetail> streetDetails;
    void bridgePath(const Attributes&, std::span<const Vertex>);
    void bridgeOutline(const Attributes&, std::span<const Vertex>);
    void finishBridges();
    struct Deck {
        Vertex start, finish;
        float width;
        int layer;
        uint32_t flags;
    };
    std::vector<Deck> decks, ways;

    std::vector<float> streetDistance;
    std::vector<uint8_t> density, contact, confidence;
    std::vector<uint16_t> vegetation; // precedence and painted value, worker only
};
} // namespace frog::vector_tile
