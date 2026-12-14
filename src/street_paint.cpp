#include "vector_internal.hpp"
#include "regions.hpp"
#include <numeric>

namespace frog::vector_tile {
namespace {
// The old fourth GPU word was only used as an 8-bit swatch. Leave the
// source line intact for vehicles, then reuse the other bits for a range
// of crossing records at the end of the same, fixed-size GPU slot.
constexpr unsigned maxMeetings = 7;
constexpr unsigned paintLimit = maxStreetLines * 4;
static_assert(paintLimit == 131072);
enum District : uint32_t { Other, Britain, France, America, Japan, Italy, Europe, South };
District district(Geo at) {
    switch (architecture::locate(at).region) {
    case architecture::Britain:
        return Britain;
    case architecture::Paris:
        return France;
    case architecture::NewYork:
    case architecture::NorthAmerica:
    case architecture::California:
        return America;
    case architecture::Japan:
        return Japan;
    case architecture::Italy:
        return Italy;
    case architecture::Alpine:
    case architecture::Nordic:
    case architecture::Continental:
        return Europe;
    case architecture::Mediterranean:
        return South;
    default:
        return Other;
    }
}

float dot2(Point a, Point b) {
    return a.x * b.x + a.z * b.z;
}
float wedge(Point a, Point b) {
    return a.x * b.z - a.z * b.x;
}
Point diff(Point a, Point b) {
    return {a.x - b.x, a.z - b.z};
}
// Where an exact surface is unavailable, restrict historic setts to
// minor streets in older districts. A paved tag alone is ambiguous.
bool settPaving(const VectorTile& tile, const StreetLine& line, District region) {
    if ((line.traits & 4095u) > 800u || (line.traits & 0xe000u) ||
        (region != France && region != America && region != Italy))
        return false;
    double x0 = int(line.a & 65535) - 24576, z0 = int(line.a >> 16) - 24576;
    double x1 = int(line.b & 65535) - 24576, z1 = int(line.b >> 16) - 24576;
    double k = tile.span / (128. * 512. * radius * rad);
    double y = tile.origin.lat - k * (z0 + z1);
    double x = tile.origin.lon + k * (x0 + x1) / std::cos(tile.origin.lat * rad);
    bool slopes = region == France && y > 48.8807 && y < 48.8921 && x > 2.327 && x < 2.351;
    bool lofts = region == America && y > 40.7186 && y < 40.7281 && x > -74.0061 && x < -73.9957 &&
                 std::abs(z1 - z0) > std::abs(x1 - x0);
    bool historic = region == Italy && std::abs(y - 45.465) < .015 && std::abs(x - 9.189) < .017;
    return slopes || lofts || (historic && (line.seed & 3u) != 0);
}
struct Meeting {
    float along;  // metres from start of the segment, can extend into adjacent segments
    float extent; // lateral street's projected half width on this segment
    float slope;  // skew of the transverse kerb
    bool major;
};
struct Segment {
    Point a, b, d;
    float length, width;
    unsigned id, layer;
    int next[2]{-1, -1};
    bool fork[2]{};
    std::array<Meeting, maxMeetings> crossings{};
    unsigned count{};
    float west() const { return std::min(a.x, b.x); }
    bool junction(float t) const {
        if (t > 1.1f && t < length - 1.1f)
            return true;
        return fork[t > length * .5f];
    }
    void add(Meeting m) {
        for (unsigned i = 0; i < count; i++) {
            auto& old = crossings[i];
            if (std::abs(m.along - old.along) < 1.7f) {
                if (m.extent > old.extent)
                    old = m;
                return;
            }
        }
        if (count < maxMeetings)
            crossings[count++] = m;
    }
};

struct Node {
    uint32_t packed;
    int id;
};

// A vertex may just be a bend or the end of an MVT feature. Only accept
// true branches. Follow the straightest arm so compact polylines do not
// lose a crossing when the last few metres contain multiple vertices.
void connect(std::vector<Segment>& roads, std::vector<Node>& nodes) {
    std::sort(nodes.begin(), nodes.end(), [](Node a, Node b) {
        if (a.packed != b.packed)
            return a.packed < b.packed;
        return a.id < b.id;
    });
    for (size_t i = 0, j; i < nodes.size(); i = j) {
        j = i + 1;
        while (j < nodes.size() && nodes[i].packed == nodes[j].packed)
            ++j;
        if (j - i < 2 || j - i > 16)
            continue;
        for (size_t p = i; p < j; p++) {
            int a = nodes[p].id;
            auto& road = roads[a / 2];
            int arms = 0;
            float best = .83f;
            for (size_t q = i; q < j; q++) {
                int b = nodes[q].id;
                auto& other = roads[b / 2];
                if (p == q || other.layer != road.layer)
                    continue;
                ++arms;
                float straight = dot2(road.d, other.d) * ((a ^ b) & 1 ? 1.f : -1.f);
                if (straight > best) {
                    best = straight;
                    road.next[a & 1] = b;
                }
            }
            road.fork[a & 1] = arms >= 2;
        }
    }
}

// Also find T-junctions and uninterrupted roads which have no vertex at
// the intersection. Restrict the sweep to likely urban carriageways and
// keep a hard cap on pair tests even for pathological overlapping data.
void intersectStreets(std::vector<Segment>& roads) {
    std::vector<unsigned> order(roads.size());
    std::iota(order.begin(), order.end(), 0u);
    std::sort(order.begin(), order.end(), [&](unsigned i, unsigned j) {
        if (roads[i].west() != roads[j].west())
            return roads[i].west() < roads[j].west();
        return i < j;
    });
    int budget = 650000;
    constexpr float eps = .72f;
    for (size_t i = 0; i < order.size(); i++) {
        auto& a = roads[order[i]];
        float east = std::max(a.a.x, a.b.x) + eps;
        for (size_t j = i + 1; j < order.size(); j++) {
            auto& b = roads[order[j]];
            if (b.west() > east)
                break;
            if (--budget < 0)
                return;
            if (a.layer != b.layer || std::min(a.a.z, a.b.z) > std::max(b.a.z, b.b.z) + eps ||
                std::max(a.a.z, a.b.z) < std::min(b.a.z, b.b.z) - eps)
                continue;
            float cross = wedge(a.d, b.d);
            if (std::abs(cross) < .694f)
                continue;
            Point delta = diff(b.a, a.a);
            float s = wedge(delta, b.d) / cross, t = wedge(delta, a.d) / cross;
            if (s < -eps || t < -eps || s > a.length + eps || t > b.length + eps ||
                !(a.junction(s) || b.junction(t)))
                continue;
            float skew = dot2(a.d, b.d) / cross;
            a.add({s, b.width / std::abs(cross), skew, b.width >= 4.9f});
            b.add({t, a.width / std::abs(cross), -skew, a.width >= 4.9f});
        }
    }
}

void extend(Segment& leg, const std::vector<Segment>& roads, int end) {
    float distance = 0.f;
    int id = leg.next[end];
    for (int i = 0; i < 8 && id >= 0 && distance < 26.f; i++) {
        const auto& s = roads[id / 2];
        if (std::abs(dot2(s.d, leg.d)) < .82f || leg.id == s.id)
            return;
        for (unsigned j = 0; j < s.count; j++) {
            Meeting m = s.crossings[j];
            float off = distance + ((id & 1) ? s.length - m.along : m.along);
            if (off > 26.f)
                continue;
            m.along = end ? leg.length + off : -off;
            leg.add(m);
        }
        distance += s.length;
        id = s.next[1 - (id & 1)];
    }
}

uint32_t pack(Meeting m, bool before, bool after) {
    // 1/8 m for the centre, 1/10 m for the projected half-width, 1/16
    // for the skew. Suppress overlapping zebra bars on tight islands.
    auto q = uint32_t(std::clamp(std::lround((m.along + 32.f) * 8.f), 0l, 65535l));
    auto width = uint32_t(std::clamp(std::lround(m.extent * 10.f), 0l, 127l));
    auto slope = uint32_t(std::clamp(16l + std::lround(m.slope * 16.f), 0l, 31l));
    return q | (width << 16) | (slope << 23) | (uint32_t(before) << 28) | (uint32_t(after) << 29) |
           (uint32_t(m.major) << 30);
}
} // namespace

uint32_t streetRegion(Geo origin) {
    return district(origin);
}

void TileBuilder::finishStreets() {
    if (out.streets.empty())
        return;
    auto& words = out.streetPaint;
    auto count = out.streets.size();
    words.reserve(std::min(size_t(paintLimit), count * 6));
    std::vector<Segment> roads;
    std::vector<Node> nodes;
    auto region = district(out.origin);
    const float unit = float(metresPerPixel());
    auto unpack = [&](uint32_t v) {
        return Point{(float(v & 65535u) / 64.f - 384.f) * unit, (float(v >> 16u) / 64.f - 384.f) * unit};
    };
    for (unsigned i = 0; i < count; i++) {
        const auto& s = out.streets[i];
        auto detail = streetDetails[i];
        float width = float(s.traits & 4095u) * .005f;
        bool stone = width >= 3.7f && !(s.traits & 0xe000u) &&
                     (detail.paving == Paving::stone ||
                      (detail.paving == Paving::unknown && settPaving(out, s, region)));
        bool gravel = detail.paving == Paving::loose;
        // [0..6] stable way swatch, 7 special finish, [8..10] region,
        // 11 loose aggregate, [12..14] approach count, [15..31] offset.
        uint32_t appearance = ((s.seed >> 8u) & 127u) | (uint32_t(detail.special || stone) << 7u) |
                              (region << 8u) | (uint32_t(gravel) << 11u);
        words.insert(words.end(), {s.a, s.b, s.traits, appearance});
        if ((s.traits & 0xe000u) || width < 3.7f || gravel)
            continue;
        Point a = unpack(s.a), b = unpack(s.b), d = diff(b, a);
        float len = std::sqrt(dot2(d, d));
        if (len < .12f)
            continue;
        int id = int(roads.size()) * 2;
        nodes.push_back({s.a, id});
        nodes.push_back({s.b, id + 1});
        roads.push_back({a, b, {d.x / len, d.z / len}, len, width, i, detail.layer});
    }
    connect(roads, nodes);
    intersectStreets(roads);
    for (auto leg : roads) {
        extend(leg, roads, 0);
        extend(leg, roads, 1);
        if (!leg.count || words.size() + leg.count > paintLimit)
            continue;
        std::sort(leg.crossings.begin(), leg.crossings.begin() + leg.count,
                  [](Meeting a, Meeting b) { return a.along < b.along; });
        words[4 * leg.id + 3] |= (leg.count << 12u) | (uint32_t(words.size()) << 15u);
        auto clear = [&](unsigned i, unsigned j) {
            auto a = leg.crossings[i], b = leg.crossings[j];
            return b.along - a.along > a.extent + b.extent + 10.f;
        };
        for (unsigned i = 0; i < leg.count; i++)
            words.push_back(
                pack(leg.crossings[i], !i || clear(i - 1, i), i + 1 == leg.count || clear(i, i + 1)));
    }
    // Keep the following copied vertex records aligned as before.
    words.resize((words.size() + 3) & ~size_t(3));
}
} // namespace frog::vector_tile
