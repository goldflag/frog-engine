#include "bay_mobility.hpp"
#include "bay_fronts.hpp"
#include "bay_streets.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <unordered_map>

namespace frog {
namespace {
using namespace street;

Point operator+(Point a, Point b) {
    return {a.x + b.x, a.z + b.z};
}
Point operator-(Point a, Point b) {
    return {a.x - b.x, a.z - b.z};
}
Point operator*(Point a, float b) {
    return {a.x * b, a.z * b};
}
Point right(Point a) {
    return {-a.z, a.x};
}
float dot(Point a, Point b) {
    return a.x * b.x + a.z * b.z;
}
float cross(Point a, Point b) {
    return a.x * b.z - a.z * b.x;
}
float sq(float v) {
    return v * v;
}
float norm2(Point d) {
    return dot(d, d);
}
float norm(Point p) {
    return std::sqrt(norm2(p));
}
Point unit(Point p) {
    return p * (1.f / std::max(norm(p), .001f));
}
float maxAbs(Point p) {
    return std::max(std::abs(p.x), std::abs(p.z));
}
uint32_t mix(uint32_t n) {
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    return n ^ (n >> 16);
}
float noise(uint32_t s) {
    return float(mix(s) >> 8) * (1.f / 16777216.f);
}
uint32_t seedAt(Point p) {
    return mix(uint32_t(int(p.x * 32)) * 0x9e3779b9u + uint32_t(int(p.z * 32)));
}
float ground(Terrain t, Point p) {
    return float(.1 * elevation(t.bay, p.x, p.z, bayExtent));
}
// The independently animated First and Fremont circuit in traffic.cpp
// already passes under the transit centre. Leave its corners clear.
bool downtown(Point p) {
    float a = std::abs(p.x + p.z - 3743.f), b = std::abs(p.x - p.z - 2830.f);
    return a < 299 && b < 97 && (a > 251 || b > 52);
}

// Conservatively index surveyed building extents and trunks. Expand the
// bin range once, then query one bucket per sidewalk or lane sample.
struct Lots {
    static constexpr int bins = 1024;
    static constexpr float pad = 3.65f;
    static int bin(float x) { return std::clamp(int(x / 24.f + bins * .5f), 0, bins - 1); }
    struct Box {
        Point center, axis;
        float w, d;
    };
    struct Link {
        unsigned box, prev;
    };
    std::vector<unsigned> heads;
    std::vector<Box> boxes;
    std::vector<Link> links;
    unsigned fixed{};

    void add(Box box) {
        Point p = box.center, t = box.axis;
        float w = std::abs(t.x) * box.w + std::abs(t.z) * box.d + pad;
        float d = std::abs(t.z) * box.w + std::abs(t.x) * box.d + pad;
        unsigned i = unsigned(boxes.size());
        boxes.push_back(box);
        for (int z = bin(p.z - d); z <= bin(p.z + d); ++z)
            for (int x = bin(p.x - w); x <= bin(p.x + w); ++x) {
                auto& head = heads[z * bins + x];
                links.push_back({i, head});
                head = unsigned(links.size());
            }
    }
    bool build(const District& district) {
        heads.resize(bins * bins);
        const auto& r = district.table.region[1];
        auto count = district.buildings.size() + r.crowns;
        if (r.firstTree > district.trees.size() || r.crowns > district.trees.size() - r.firstTree ||
            count > 650000)
            return false;
        boxes.reserve(count + 60000);
        links.reserve(count * 3 + 200000);
        for (const auto& b : district.buildings) {
            if (b.base - b.floor > 3.4f)
                continue;
            if (links.size() > 1800000)
                return false;
            add({{b.center.x, b.center.z}, {b.axes.x, b.axes.y}, b.axes.z, b.axes.w});
        }
        for (unsigned i = r.firstTree; i < r.firstTree + r.crowns; ++i) {
            auto tree = district.trees[i];
            Point p{(tree.position & 65535u) * .375f - 12288.f, (tree.position >> 16) * .375f - 12288.f};
            float height = float(tree.traits & 255u) * .25f;
            float trunk = std::clamp(height * .024f, .15f, .56f);
            if (i - district.table.firstStreetTree < district.table.streetTreeCount)
                trunk = std::clamp(float((tree.traits >> 24) & 63u) * .01f, height * .009f, height * .036f);
            add({p, {1, 0}, trunk, trunk});
        }
        fixed = unsigned(boxes.size());
        return true;
    }
    bool fits(Pose pose, Dimensions size) const {
        auto p = pose.center;
        Occupancy::Body car{pose, size.length * .5f + .23f, size.width * .5f + .08f, 0};
        for (unsigned i = heads[bin(p.z) * bins + bin(p.x)]; i; i = links[i - 1].prev) {
            const auto& b = boxes[links[i - 1].box];
            if (car.touches({{b.center, b.axis}, b.w, b.d, 0}))
                return false;
        }
        return true;
    }
    bool clear(Point q, float radius, bool ignoreLanes = false) const {
        if (maxAbs(q) > 10784 || downtown(q))
            return false;
        for (unsigned i = heads[bin(q.z) * bins + bin(q.x)]; i; i = links[i - 1].prev) {
            const auto& b = boxes[links[i - 1].box];
            if (ignoreLanes && links[i - 1].box >= fixed)
                continue;
            Point d = q - b.center;
            if (std::abs(dot(d, b.axis)) < b.w + radius && std::abs(cross(d, b.axis)) < b.d + radius)
                return false;
        }
        return true;
    }
};

// One phase per approach pair. The axes follow the actual junction so
// a diagonal crossing on a rotated part of the grid still alternates.
constexpr int cycle = 32, green = 14;
constexpr float acceleration = 3.6f;
struct Junction {
    Point axis;
    int offset;
    bool signal;
    int phase(Point direction) const {
        return (offset + (std::abs(dot(axis, direction)) > .7f ? 0 : cycle / 2)) % cycle;
    }
};
double modulo(double x, double span) {
    double v = std::fmod(x, span);
    return v < 0 ? v + span : v;
}
struct Station {
    Point p;
    float s;
};
// The front car begins one fitting length before the painted stop line.
// Every connection reaches the next stop in an integral number of
// signal periods plus the difference in phase between the two junctions.
struct Leg {
    Point center;
    float radius;
    uint32_t first, count, seed;
    float length, speed;
    int start, seconds, lap;
    unsigned cars;
    bool bus;
    uint32_t prev = 0, next = 0;
    Point at(const Station* points, float s) const {
        const Station* a = points + first;
        auto j = std::upper_bound(a + 1, a + count - 1, s, [](float v, const Station& k) { return v < k.s; });
        return j[-1].p + (j->p - j[-1].p) * ((s - j[-1].s) / (j->s - j[-1].s));
    }
};

struct Plan {
    std::vector<Station> stations;
    std::vector<Leg> legs;
    // Names are biased by one so zero keeps a post unlabelled when the
    // map is missing names or the identity of a crossing is ambiguous.
    struct Control {
        uint32_t across{}, along{};
        int8_t phase = -1;
        bool signal{}, turn{};
    };
    std::vector<Control> control;
    // Reserve the swept extent of every lane, including rear overhang
    // through turns. A parked car never has to disappear to admit traffic.
    void reserveLanes(Lots& lots) const {
        for (const auto& leg : legs) {
            for (unsigned i = leg.first + 1; i < leg.first + leg.count; ++i) {
                auto a = stations[i - 1].p, b = stations[i].p;
                float half = norm(b - a) * .5f;
                lots.add(
                    {(a + b) * .5f, unit(b - a), half + (leg.bus ? 6.13f : 3.27f), leg.bus ? 1.47f : 1.19f});
            }
        }
    }
};

// Join collinear fragments into usable blocks, including OSM way seams.
// An oriented segment id is twice the catalog index plus a reversal bit.
// No lane is allowed to end mid-street. The bounded search below keeps
// only circuits whose last movement joins back to the first.
struct Network {
    const BayStreets& streets;
    const Lots& lots;
    Terrain terrain;
    Plan& plan;
    static constexpr uint32_t none = ~0u;
    struct End {
        uint32_t link = none, node = none;
    };
    struct Node {
        Junction control;
        uint32_t first = none;
    };
    struct Block {
        Point a, b, first, last;
        float length, cutA, cutB, offset;
        uint32_t id, end, nodeA, nodeB, sibling = none;
    };
    std::vector<End> ends;
    std::vector<Node> nodes;
    std::vector<Block> blocks;
    std::vector<uint32_t> order, assignment;
    std::vector<bool> used;
    std::array<uint32_t, 12> path{};
    unsigned trials = 0;
    bool arterial = false;
    BayStreet line(uint32_t id) const {
        auto s = streets[id >> 1];
        if (id & 1) {
            std::swap(s.a, s.b);
            std::swap(s.junctionA, s.junctionB);
        }
        return s;
    }
    Network(const BayStreets& streets, const Lots& lots, Terrain terrain, Plan& plan)
        : streets(streets), lots(lots), terrain(terrain), plan(plan) {}
    void connect() {
        struct Key {
            Point p;
            uint32_t id;
        };
        std::vector<Key> keys;
        keys.reserve(streets.size());
        ends.resize(2 * streets.size());
        plan.control.resize(ends.size());
        used.resize(ends.size());
        for (uint32_t i = 0; i < streets.size(); ++i) {
            auto s = streets[i];
            if (s.closed || s.kind < BayStreet::Minor || s.kind > BayStreet::Trunk)
                continue;
            keys.push_back({s.a, 2 * i});
            keys.push_back({s.b, 2 * i + 1});
        }
        std::sort(keys.begin(), keys.end(), [](Key a, Key b) {
            if (a.p.x != b.p.x)
                return a.p.x < b.p.x;
            if (a.p.z != b.p.z)
                return a.p.z < b.p.z;
            return a.id < b.id;
        });
        for (unsigned i = 0, j = 0; i < keys.size(); i = j) {
            auto p = keys[i].p;
            j = i + 1;
            while (j < keys.size() && norm2(keys[j].p - p) == 0)
                ++j;
            if (j - i == 2) {
                unsigned a = keys[i].id, b = keys[i + 1].id;
                auto u = line(a), v = line(b);
                if (u.kind == v.kind && u.oneWay == v.oneWay && (!u.oneWay || ((a ^ b) & 1)) &&
                    dot(unit(u.b - p), unit(v.b - p)) < -.91f) {
                    ends[a].link = b;
                    ends[b].link = a;
                }
                continue;
            }
            if (j - i < 3 || j - i > 5 || maxAbs(p) > 10780)
                continue;
            uint32_t major = 0;
            Point axis{};
            for (auto k = i; k < j; ++k) {
                auto s = line(keys[k].id);
                if (s.kind > major) {
                    major = s.kind;
                    axis = unit(s.b - p);
                }
            }
            Junction junction{axis, int(seedAt(p) % cycle), major >= BayStreet::Tertiary};
            for (auto k = i; k < j; ++k) {
                auto id = keys[k].id;
                ends[id].node = uint32_t(nodes.size());
                int phase = junction.phase(unit(line(id).b - p));
                auto& control = plan.control[id];
                control.phase = int8_t(phase);
                control.signal = junction.signal;
                if (!streets.name(id / 2).empty())
                    control.along = id / 2 + 1;
                float best = .5f;
                for (auto m = i; m < j; ++m) {
                    auto side = keys[m].id;
                    float score = std::abs(dot(unit(line(id).b - p), unit(line(side).b - p)));
                    if (score >= best || streets.name(side / 2).empty())
                        continue;
                    best = score;
                    control.across = side / 2 + 1;
                }
            }
            nodes.push_back({junction});
        }
    }
    void join() {
        for (uint32_t start = 0; start < ends.size(); ++start) {
            if (ends[start].node == none)
                continue;
            auto line0 = line(start);
            if ((start & 1) && line0.oneWay)
                continue;
            auto s = line0;
            float length = norm(s.b - s.a);
            uint32_t end = start ^ 1;
            for (int q = 0; q < 32 && ends[end].link != none; ++q) {
                end = ends[end].link;
                s = line(end);
                length += norm(s.b - s.a);
                end ^= 1;
            }
            auto a = ends[start].node, b = ends[end].node;
            if (b == none || a == b || length < 46 || length > 510 || length > norm(s.b - line0.a) * 1.08f ||
                line0.junctionA == 0 || s.junctionB == 0)
                continue;
            auto kind = s.kind;
            float offset = kind == BayStreet::Minor      ? .38f
                           : kind == BayStreet::Tertiary ? 1.38f
                                                         : s.half * (s.oneWay ? .47f : .25f);
            Block block{line0.a,
                        s.b,
                        unit(line0.b - line0.a),
                        unit(s.b - s.a),
                        length,
                        line0.junctionA,
                        s.junctionB,
                        offset,
                        start,
                        end,
                        a,
                        b,
                        nodes[a].first};
            nodes[a].first = uint32_t(blocks.size());
            order.push_back(uint32_t(blocks.size()));
            blocks.push_back(block);
        }
        std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) {
            uint32_t u = streets[blocks[a].id / 2].kind, v = streets[blocks[b].id / 2].kind;
            return u != v ? u > v : mix(a) < mix(b);
        });
    }

    // Arc-length samples through a corner. Tangents match both streets at
    // the ends. Short linear fragments are joined at the bisector instead
    // of introducing a sideways jump when the lane is offset.
    bool leg(const Block& in, const Block& out) {
        const auto& a = nodes[in.nodeB].control;
        const auto& b = nodes[out.nodeB].control;
        const int phase = a.phase(in.last), next = b.phase(out.last);
        Point start = in.b - in.last * (in.cutB + 8.f) + right(in.last) * in.offset;
        Point exit = out.a + out.first * (out.cutA + 4.f) + right(out.first) * out.offset;
        Point stop = out.b - out.last * (out.cutB + 8.f) + right(out.last) * out.offset;
        auto& route = plan.stations;
        uint32_t first = uint32_t(route.size());
        route.push_back({start, 0});
        float length = 0;
        auto at = [&](Point p) {
            float ds = norm(p - route.back().p);
            if (ds < .02f)
                return;
            length += ds;
            route.push_back({p, length});
        };
        auto d = in.last, e = out.first;
        bool turning = dot(d, e) < .88f;
        float da = norm(exit - start) / 3.f, db = da;
        if (turning) {
            da = .556f * cross(exit - start, e) / cross(d, e);
            db = .556f * cross(d, exit - start) / cross(d, e);
            if (da < 1.86f || db < 1.86f || da > 12 || db > 12)
                return false;
        }
        auto s = start + d * da, f = exit - e * db;
        int steps = turning ? 16 : 6;
        for (int j = 1; j <= steps; ++j) {
            float u = float(j) / steps, v = 1 - u;
            at(start * (v * v * v) + s * (3 * u * v * v) + f * (3 * u * u * v) + exit * (u * u * u));
        }
        uint32_t id = out.id;
        float along = 0;
        while ((id ^ 1) != out.end) {
            auto line0 = line(id);
            along += norm(line0.b - line0.a);
            id = ends[id ^ 1].link;
            auto line1 = line(id);
            Point d = unit(line0.b - line0.a), e = unit(line1.b - line1.a);
            if (along <= out.cutA + 4.f || out.length - along <= out.cutB + 8.f) {
                if (dot(d, e) < .991f)
                    return false;
                continue;
            }
            auto tangent = unit(d + e);
            Point p = line0.b + right(tangent) * (out.offset / dot(d, tangent));
            if (dot(d, e) < .9998f) {
                float r = std::min({norm(line0.b - line0.a) * .46f, norm(line1.b - line1.a) * .46f,
                                    along - out.cutA - 4.f, out.length - along - out.cutB - 8.f, 8.f});
                at(p - d * r);
                for (int j = 1; j <= 6; ++j) {
                    float u = float(j) / 6;
                    at(p + (e * sq(u) - d * sq(1 - u)) * r);
                }
            } else {
                at(p);
            }
        }
        at(stop);
        if (length < 34)
            return false;
        // Trunks, low building parts, folded edges and stretches of water
        // exclude an entire route before it becomes a source of traffic.
        Point previous = start;
        float prevHeight = ground(terrain, start);
        float radius = 0;
        Point center = (start + stop) * .5f;
        for (size_t k = first + 1; k < route.size(); ++k) {
            auto& station = route[k];
            radius = std::max(radius, norm2(station.p - center));
            auto u = route[k - 1].p, delta = station.p - u;
            float step = station.s - route[k - 1].s;
            int checks = int(std::ceil(step / 1.94f));
            for (int j = 1; j <= checks; ++j) {
                auto q = u + delta * (float(j) / checks);
                if (!lots.clear(q, 1.49f))
                    return false;
                float h = ground(terrain, q);
                if (h < .36f || sq(h - prevHeight) > .34f * .34f * norm2(q - previous))
                    return false;
                previous = q;
                prevHeight = h;
            }
        }
        float speed = turning ? 5.84f : (out.offset < 1 ? 7.83f : 10.47f);
        float duration = length / speed + acceleration;
        int seconds = next - phase;
        while (seconds < duration + 1.1f)
            seconds += cycle;
        // Keep the downstream queue clear before the next platoon.
        speed = std::min(speed, length / std::max(1.f, seconds - 18.f - acceleration));
        if (speed < 3.05f)
            return false;
        plan.legs.push_back({center, std::sqrt(radius) + 15, first, uint32_t(route.size() - first), 0, length,
                             speed, phase, seconds, 0, 0, false});
        return true;
    }
    bool finish(unsigned count) {
        const auto n = plan.legs.size(), m = plan.stations.size();
        int start = 0;
        bool wide = true;
        float slow = 11.f;
        for (unsigned k = 0; k < count; ++k) {
            const auto& in = blocks[path[(k + count - 1) % count]];
            const auto& out = blocks[path[k]];
            if (!leg(in, out)) {
                plan.legs.resize(n);
                plan.stations.resize(m);
                return false;
            }
            auto& leg = plan.legs.back();
            if (!k)
                start = leg.start;
            leg.start = start;
            start += leg.seconds;
            wide &= out.offset > 1.f;
            slow = std::min(slow, leg.speed);
        }
        uint32_t seed = mix(blocks[path[0]].id + 181u);
        for (unsigned k = 0; k < count; ++k) {
            auto& block = blocks[path[k]];
            used[block.id] = true;
            const auto& approach = blocks[path[(k + count - 1) % count]];
            if (dot(approach.last, block.first) < .92f)
                plan.control[block.id].turn = true;
            if (line(block.id).kind == BayStreet::Minor)
                used[block.end] = true;
            assignment.push_back(path[k]);
            auto& leg = plan.legs[n + k];
            leg.lap = start - plan.legs[n].start;
            leg.seed = seed;
            leg.cars = slow < 3.92f ? 1 : wide && slow > 5.10f ? 3 : 2;
            leg.bus = wide && slow > 3.92f;
            leg.prev = uint32_t(n + (k + count - 1) % count);
            leg.next = uint32_t(n + (k + 1) % count);
        }
        return true;
    }
    int turn(Point d, Point e) const {
        if (dot(d, e) > .92f)
            return 0;
        if (dot(d, e) > -.39f && cross(d, e) > .85f)
            return 1;
        return 99;
    }
    bool extend(unsigned count, int bends) {
        if (++trials > 48 || count == path.size())
            return false;
        const auto& prev = blocks[path[count - 1]];
        const auto& root = blocks[path[0]];
        // Prefer continuing along a street, then the shortest return.
        for (int attempt = 0; attempt < 2; ++attempt) {
            int desired = count <= 3 ? attempt : 1 - attempt;
            for (auto i = nodes[prev.nodeB].first; i != none; i = blocks[i].sibling) {
                const auto& current = blocks[i];
                if (used[current.id] || (arterial && current.offset < 1.f))
                    continue;
                int t = turn(prev.last, current.first);
                if (t != desired || t + bends > 4)
                    continue;
                path[count] = i;
                if (current.nodeB == root.nodeA) {
                    if (count >= 3 && t + bends + turn(current.last, root.first) == 4 && finish(count + 1))
                        return true;
                    continue;
                }
                bool repeat = false;
                for (unsigned k = 0; k < count; ++k)
                    repeat |= blocks[path[k]].nodeB == current.nodeB;
                if (!repeat && extend(count + 1, t + bends))
                    return true;
            }
        }
        return false;
    }
    void build() {
        connect();
        join();
        // Keep continuous commercial corridors open for transit before
        // filling shorter circuits through residential streets.
        for (bool majorOnly : {true, false})
            for (auto i : order) {
                arterial = majorOnly;
                if (used[blocks[i].id] || (arterial && blocks[i].offset < 1.f))
                    continue;
                path[0] = i;
                trials = 0;
                extend(1, 0);
            }
        // A long bus swings out over the centre of a tight turn. Use
        // transit only on circuits without oncoming traffic on the exit
        // of such a turn.
        for (unsigned first = 0; first < plan.legs.size();) {
            auto last = plan.legs[first].prev;
            bool transit = plan.legs[first].bus;
            for (unsigned k = first; transit && k <= last; ++k) {
                auto& b = blocks[assignment[k]];
                if (used[b.end] && (plan.control[b.id].turn || b.offset < 1.48f))
                    transit = false;
            }
            for (unsigned k = first; k <= last; ++k)
                plan.legs[k].bus = transit;
            first = last + 1;
        }
    }
};

// Fixtures are cached only along nearby streets. Baked curb and
// catalogue coordinates are both checked so a small registration error
// does not put a meter on pavement belonging to a different street.
struct Fixture {
    Pose pose;
    Look look;
    uint32_t seed;
};
struct Row {
    std::vector<Fixture> props;
    std::vector<WalkRoute> paths;
};

struct Sidewalk {
    const Lots& lots;
    const bay::RoadMap& road;
    Terrain terrain;
    const BayStreet& line;
    Row& row;
    Point along, side;
    float length, sign, start, end;
    uint32_t seed;
    bool busy, shops;

    Point point(float s, float x) const { return line.a + along * s + side * (line.half + x); }
    static bool driveway(Point p) {
        // Curb cuts at 710–720 Steiner. Most other streets lack survey
        // data for individual house doors, so leave irregular gaps.
        return p.x > 0 && p.x < 12 && p.z > 1845 && p.z < 1892;
    }
    static bool ferryFixtures(Point p) {
        // Harry Bridges Plaza already has surveyed lights, shelters and
        // bollards. Leave the adjacent green bicycle lane clear as well.
        Point offset = p - Point{3461.7002f, -271.60473f};
        constexpr Point quay{.59130965f, .80644460f};
        float u = dot(offset, quay), v = cross(quay, offset);
        bool plaza = std::abs(u) < 103.f && v > 19.f && v < 81.f - .0018f * u * u;
        bool marketRamp = v > 79.f && v < 89.f && std::abs(u - .166f * v + .82f) < 7.25f;
        return plaza || marketRamp;
    }
    bool usable(Point p, float radius) const {
        return lots.clear(p, radius) && !driveway(p) && ground(terrain, p) > .41f;
    }
    void post(Kind kind, float s, float x, Point direction, uint32_t value = 0) const {
        if (s < .65f || s > length - .65f)
            return;
        auto p = point(s, x);
        if ((kind == Mast || kind == Lantern || kind == Bin || kind == Hydrant) && ferryFixtures(p))
            return;
        if (!usable(p, .61f) || road(p).curb < -.09f)
            return;
        for (auto& other : row.props)
            if (other.look.kind >= Mast && norm2(other.pose.center - p) < sq(1.28f))
                return;
        uint32_t color = kind == Hydrant ? (value % 5 == 1 ? 0x1d4980u : 0xd5d6cbu) : 0u;
        row.props.push_back({{p, direction}, {kind, color}, value});
    }
    void dress(const Plan& plan, uint32_t id) const {
        auto major = line.kind >= BayStreet::Secondary;
        auto junction = sign > 0 ? line.junctionB : line.junctionA;
        auto control = plan.control[2 * id + unsigned(sign > 0)];
        if (junction > 0 && control.phase >= 0) {
            if (sign > 0 || !line.oneWay) {
                float stop = junction + 4.65f;
                size_t before = row.props.size();
                post(control.signal ? Red : StopSign, sign > 0 ? length - stop : stop, .66f, along * sign,
                     unsigned(control.phase));
                if (row.props.size() != before) {
                    auto p = row.props.back().pose.center;
                    if (control.across && lots.clear(p + side * 1.3f, .33f, true))
                        row.props.push_back({{p, right(side) * -1.f}, {Blade, control.across}, 0});
                    if (control.along)
                        row.props.push_back({{p, right(along) * sign}, {Blade, control.along}, 1});
                }
            }
            // Cross only when a conflicting right turn cannot enter the
            // crosswalk. An amber interval follows the walk window.
            if (control.signal && !control.turn && length > junction + 8.f &&
                noise(seed + 351) < (shops  ? .83f
                                     : busy ? .49f
                                            : .13f)) {
                float s = sign > 0 ? length - junction - 2.15f : junction + 2.15f;
                float span = 2.f * (line.half + 1.22f);
                auto a = line.a + along * s - side * (span * .5f);
                bool clear = lots.clear(a, 1.04f) && lots.clear(a + side * span, 1.04f);
                for (float x = 0; x < span + .55f && clear; x += .62f) {
                    auto p = a + side * x;
                    clear = lots.clear(p, 1.27f, true) && ground(terrain, p) > .51f;
                }
                if (clear) {
                    int release = (control.phase + cycle / 2) % cycle;
                    float speed = std::max(span / (green - 2.55f), 1.12f + .32f * noise(seed));
                    unsigned people = shops && noise(seed + 8) < .64f ? 2 : 1;
                    row.paths.push_back({a, side, span, speed, mix(seed + 712), people, 0, true, false,
                                         uint8_t(release), cycle});
                }
            }
        }
        if (end < start + 2.f || length < 18.f)
            return;
        if (noise(seed + 4) < (shops ? .52f : .23f))
            post(Hydrant, start + 1.31f, .49f, side * -1.f, seed);
        if (busy && noise(seed + 9) < .58f)
            post(Bin, end - 1.95f, .59f, along * sign);
        // The park-side lamp opposite 710 Steiner is visible in the
        // Alamo Square survey. Keep its base, clearance checks and light
        // on the same street segment as the rest of the local furniture.
        constexpr Point park{-0.51f, 1881.48f};
        float at = dot(park - line.a, along);
        if (at >= start && at < end && norm2(point(at, .61f) - park) < .16f)
            post(Mast, at, .61f, side * -1.f);
        else {
            float spacing = major ? 44.f : 68.f;
            for (float s = start + 4.f + noise(seed + 3) * spacing * .62f; s < end - 3.f; s += spacing)
                post(shops && !major ? Lantern : Mast, s, .61f, side * -1.f);
        }
        if (major)
            return;

        bool marked = line.kind == BayStreet::Tertiary;
        constexpr float stall = 6.144f; // sfPaint()
        float shift = marked ? std::fmod(line.along, stall) : stall * noise(seed + 12);
        float a = start + (line.junctionA ? 7.65f : 2.64f);
        float b = end - (line.junctionB ? 7.65f : 2.64f);
        float first = (std::ceil((a + shift) / stall - .5f) + .5f) * stall - shift;
        float fill = shops ? .78f : .42f + .34f * noise(seed + 1);
        for (float s = first; s <= b; s += stall) {
            uint32_t key = mix(seed + uint32_t(32.f * s));
            if (shops && marked)
                post(Meter, s - 2.51f, .49f, side * -1.f);
            if (noise(key + 1) > fill || (!shops && noise(seed + uint32_t(s / 26.f)) < .15f))
                continue;
            auto look = bayCar(key, true);
            auto size = dimensions(look.kind);
            float swing = (noise(key + 5) - .5f) * .027f;
            Point axis = unit(along + side * swing) * (line.oneWay ? 1.f : sign);
            auto p = point(s + (.19f * (noise(key + 6) - .5f)), -1.225f + .117f * (noise(key + 7) - .5f));
            auto far = dimensions(distant(look.kind));
            size.length = std::max(size.length, far.length);
            size.width = std::max(size.width, far.width);
            if (!usable(p, .42f) || road(p).curb > -.5f || !lots.fits({p, axis}, size))
                continue;
            auto arm = axis * (size.length * .5f);
            if (!usable(p + arm, .42f) || !usable(p - arm, .42f))
                continue;
            auto q = side * (size.width * .5f);
            if (road(p + arm + q).curb > .105f || road(p - arm + q).curb > .105f || road(p + q).curb > .105f)
                continue;
            auto outer = q + side * .84f;
            if (road(p + outer).curb < .07f || road(p + arm + outer).curb < -.04f ||
                road(p - arm + outer).curb < -.04f)
                continue;
            if (!lots.clear(p + arm + q, .17f, true) || !lots.clear(p - arm + q, .17f, true) ||
                !lots.clear(p + arm - q, .17f, true) || !lots.clear(p - arm - q, .17f, true))
                continue;
            auto c = contactPlane({p, axis}, axle(look.kind), size.width - .19f,
                                  [&](Point q) { return ground(terrain, q); });
            if (std::abs(c.pitch) > .306f || std::abs(c.roll) > .15f)
                continue;
            look.rgb |= parkedCar;
            row.props.push_back({{p, axis}, look, key});
        }
    }

    void paths() const {
        if (end - start < 7)
            return;
        const float begin = start + .9f, finish = end - .9f;
        const int n = int(std::ceil((finish - begin) / .89f));
        float step = (finish - begin) / n;
        int run = 0, from = 0;
        for (int i = 0; i <= n; ++i) {
            float s = begin + i * step;
            int clear = 0;
            if (i < n) {
                auto p = point(s, 1.84f);
                if (lots.clear(p, .84f) && ground(terrain, p) > .55f && road(p).curb > .92f) {
                    clear = 1;
                    auto q = point(s, 3.32f);
                    if (lots.clear(q, .93f) && lots.clear(point(s, 2.59f), .86f) && road(q).curb > 2.32f &&
                        ground(terrain, q) > .55f)
                        clear = 2;
                }
            }
            if (clear == run)
                continue;
            float span = step * (i - from) - 1.4f;
            bool wide = run == 2;
            if (run && span >= 5.3f) {
                auto key = mix(seed + 3889 * from);
                float density = shops ? .113f : busy ? .061f : .0155f;
                unsigned walkers = unsigned(noise(key + 3) + density * span);
                if (!wide)
                    walkers = std::min(walkers, 1u);
                bool waitA = from == 0 && line.junctionA && noise(key + 4) < (shops ? .44f : .09f);
                bool waitB = i == n && line.junctionB && noise(key + 5) < (shops ? .47f : .08f);
                if (waitA && span < 9.f)
                    waitB = false;
                auto group = unsigned(waitA) + 4u * unsigned(waitB);
                if (walkers || group) {
                    float stride = 1.02f + .47f * noise(key + 6);
                    row.paths.push_back({point(begin + from * step + .7f, wide ? 2.49f : 1.84f), along, span,
                                         stride, key, walkers, group, wide, wide && shops && span > 20});
                }
            }
            run = clear;
            from = i;
        }
    }
};

void furnish(Row& row, const Lots& lots, const Plan& plan, const bay::RoadMap& road, Terrain terrain,
             const BayStreet& line, uint32_t id) {
    Point u = line.b - line.a, along = unit(u), middle = (line.b + line.a) * .5f;
    float length = norm(u);
    bool shops = bay::shops(middle, along);
    bool busy = shops || norm2(middle - Point{2310, 563}) < sq(1510) || line.kind >= BayStreet::Secondary;
    uint32_t seed = seedAt(middle) ^ line.seed;
    for (float sign : {1.f, -1.f}) {
        float a = line.junctionA > 0 ? line.junctionA + 5.17f : 1.f;
        float b = line.junctionB > 0 ? line.junctionB + 5.17f : 1.f;
        Sidewalk walk{lots,
                      road,
                      terrain,
                      line,
                      row,
                      along,
                      right(along) * sign,
                      length,
                      sign,
                      a,
                      length - b,
                      mix(seed + uint32_t(sign > 0)),
                      busy,
                      shops};
        walk.dress(plan, id);
        walk.paths();
    }
}

struct Pending {
    Pose pose;
    Look look;
    uint32_t seed;
    float r2;
};
using Bins = std::array<std::vector<Pending>, 16>;
struct View {
    const Frame& f;
    Terrain terrain;
    Point eye;
    float agl;
    double time;
    Bins& bins;
    float range;
    float range2(Point p) const { return norm2(p - eye) + sq(agl); }
    bool visible(Point p, float pad) const {
        auto d = p - eye;
        float slope = .22f * (std::abs(d.x) + std::abs(d.z));
        auto proj = [&](Float4 v) { return d.x * v.x + d.z * v.z - agl * v.y; };
        auto depth = proj(f.forwardTime);
        float slack = pad + slope * std::abs(f.forwardTime.y);
        return depth > -slack && std::abs(proj(f.rightTan)) < (depth + slack) * f.rightTan.w + pad &&
               std::abs(proj(f.upTan)) < (depth + slack) * f.upTan.w + pad + slope;
    }
    void add(Pose pose, Look look, uint32_t seed, float r2) const {
        if (!visible(pose.center, 14))
            return;
        unsigned bin = std::min(unsigned(std::sqrt(r2) / 27), 15u);
        bins[bin].push_back({pose, look, seed, r2});
    }
    void fixture(const Fixture& prop) const {
        auto look = prop.look;
        float r2 = range2(prop.pose.center);
        float reach = look.kind >= Red     ? 270.f
                      : look.kind >= Meter ? 103.f
                      : look.kind >= Stop  ? 237.f
                      : look.kind >= Mast  ? 379.f
                                           : 363.f;
        if (r2 > sq(reach))
            return;
        if (look.kind == Red) {
            auto t = modulo(time - prop.seed, cycle);
            if (t < green - 2.15f)
                look.kind = Green;
            else if (t < green)
                look.kind = Amber;
        }
        add(prop.pose, look, prop.seed, r2);
    }
    void drive(const Plan& plan, const Leg& leg) const {
        if (range2(leg.center) > sq(range + leg.radius) || !visible(leg.center, leg.radius + 14))
            return;
        auto at = [&](float s) {
            auto pts = plan.stations.data();
            if (s < 0) {
                const auto& prev = plan.legs[leg.prev];
                return prev.at(pts, prev.length + s);
            }
            if (s > leg.length)
                return plan.legs[leg.next].at(pts, s - leg.length);
            return leg.at(pts, s);
        };
        for (unsigned j = 0; j < leg.cars; ++j) {
            double clock = time - leg.start - .46 - j * 1.46;
            double group = std::floor(clock / cycle);
            for (double t = modulo(clock, cycle); t < leg.seconds; t += cycle, group -= 1.) {
                // A car has the same ID on both sides of every junction,
                // including the join at the end of a full lap.
                uint32_t groups = uint32_t(leg.lap / cycle);
                uint32_t number = uint32_t(modulo(group, groups));
                uint32_t seed = mix(leg.seed + number * 2569u);
                bool bus = leg.bus && number == leg.seed % groups;
                if (j && (bus || noise(seed + 53 * j) > .65f))
                    continue;
                uint32_t id = mix(seed + 1319 * j);
                float behind = bus ? 3.1f : 7.79f * j;
                auto look = bus ? Look{BayBus, 0xb3b5b2} : bayCar(id, false);
                float speed = leg.speed, cruise = leg.length / speed;
                float rise = std::min(float(t), acceleration);
                float brake = std::clamp(float(t) - cruise, 0.f, acceleration);
                float s = speed * (.5f * (sq(rise) - sq(brake)) / acceleration +
                                   std::clamp(float(t) - acceleration, 0.f, cruise)) -
                          behind;
                float axleHalf = axle(look.kind) * .5f;
                auto front = at(s + axleHalf), rear = at(s - axleHalf);
                Point p = (front + rear) * .5f;
                float r2 = range2(p);
                if (r2 > sq(range))
                    continue;
                add({p, unit(front - rear)}, look, id, r2);
            }
        }
    }
    void emit(Occupancy& taken, uint32_t first, std::vector<Vehicle>& out) const {
        taken.clear();
        for (auto& old : out) {
            if (old.model >= Taxi)
                continue;
            Point p{old.x, old.z};
            if (range2(p) > sq(range + 28.f) || std::abs(old.y - ground(terrain, p)) > 3.4f)
                continue;
            taken.accept({p - eye, {std::sin(old.yaw), -std::cos(old.yaw)}}, dimensions(Kind(old.model)));
        }
        size_t limit = out.size() + instanceLimit;
        unsigned triangles = 0;
        for (auto& bucket : bins)
            for (auto item : bucket) {
                auto [pose, look, seed, r2] = item;
                auto [p, d] = pose;
                bool car = look.kind < Mast;
                auto original = look.kind;
                if (car) {
                    if (r2 > (look.kind == BayBus ? sq(321.f) : sq(166.f)))
                        look.kind = distant(look.kind);
                    else if (look.kind <= Sport && r2 < sq(92.f))
                        look.kind = Kind(NearSedan + look.kind);
                }
                auto dimensionsNow = dimensions(look.kind);
                if (triangles + dimensionsNow.triangles > triangleLimit)
                    continue;
                float pitch = 0, roll = 0;
                float height = ground(terrain, p);
                if (look.kind == Blade)
                    height += 3.106f + .345f * seed;
                if (car) {
                    auto full = dimensions(original);
                    Point q = eye - p;
                    if (std::abs(cross(q, d)) < full.width * .5f + .28f &&
                        std::abs(dot(q, d)) < full.length * .5f + .35f &&
                        f.eye.y - height < (original == BayBus ? 3.36f : 2.38f))
                        continue;
                    if (!taken.accept({p - eye, d}, {std::max(full.length, dimensionsNow.length),
                                                     std::max(full.width, dimensionsNow.width), 0}))
                        continue;
                    if (r2 < sq(510.f)) {
                        auto c = contactPlane(pose, axle(original), full.width - .19f,
                                              [&](Point v) { return ground(terrain, v); });
                        height = c.y;
                        pitch = c.pitch;
                        roll = c.roll;
                    }
                    look.rgb |= (seed & 15u) << 24;
                }
                uint32_t model = look.kind < Taxi ? uint32_t(look.kind) : first + look.kind - Taxi;
                out.push_back({p.x, height, p.z, std::atan2(d.x, -d.z), pitch, look.rgb, model, roll});
                triangles += dimensionsNow.triangles;
                if (out.size() >= limit || triangles + 52 > triangleLimit)
                    return;
            }
    }
};
} // namespace

struct BayMobility::Cache {
    Plan plan;
    Lots lots;
    std::vector<uint32_t> streets;
    Point focus{1e6f, 1e6f};
    std::unordered_map<uint32_t, Row> rows;
    Occupancy taken;
    Bins bins;
    std::vector<WalkRoute> routes;
    std::vector<Point> poles;
    Pedestrians people;

    void fixtures(const BayStreets& catalog, const bay::RoadMap& roads, const View& view) {
        if (view.agl > 385.f)
            return;
        taken.clear();
        poles.clear();
        if (norm2(focus - view.eye) > sq(121.f)) {
            focus = view.eye;
            catalog.nearby(focus, 520, streets);
            std::erase_if(rows, [&](const auto& row) {
                return !std::binary_search(streets.begin(), streets.end(), row.first);
            });
        }
        for (auto id : streets) {
            auto s = catalog[id];
            if (s.closed || s.kind < BayStreet::Minor || s.kind > BayStreet::Primary)
                continue;
            auto d = s.b - s.a;
            auto a = s.a + d * std::clamp(dot(view.eye - s.a, d) / norm2(d), 0.f, 1.f);
            if (view.range2(a) > sq(396.f))
                continue;
            auto center = s.a + d * .5f;
            if (view.range2(a) > sq(190.f) && !view.visible(center, norm(d) * .5f + 21.f))
                continue;
            auto [it, inserted] = rows.try_emplace(id);
            if (inserted)
                furnish(it->second, lots, plan, roads, view.terrain, s, id);
            // Resolve close neighbours in stable segment order before the
            // camera sorts by distance. An overlapping stall at a seam
            // cannot change owner as the eye passes a distance boundary.
            bool mounted = false;
            for (const auto& prop : it->second.props) {
                auto k = prop.look.kind;
                auto p = prop.pose.center;
                if (k == Blade) {
                    if (!mounted)
                        continue;
                } else {
                    mounted = false;
                    if (view.range2(p) > sq(396.f))
                        continue;
                    if (k < Mast) {
                        if (!view.visible(p, 26))
                            continue;
                        auto size = dimensions(k), far = dimensions(distant(k));
                        if (!taken.accept(
                                {p - view.eye, prop.pose.front},
                                {std::max(size.length, far.length), std::max(size.width, far.width), 0}))
                            continue;
                    } else {
                        if (!taken.accept({p - view.eye, prop.pose.front}, {.57f, .81f, 0}))
                            continue;
                        mounted = true;
                        if (view.range2(p) < sq(187.f))
                            poles.push_back(p);
                    }
                }
                view.fixture(prop);
            }
            if (view.range2(a) < sq(161.f))
                for (const auto& path : it->second.paths)
                    if (view.range2(path.start + path.axis * (path.length * .5f)) <
                        sq(path.length * .5f + 153.f))
                        routes.push_back(path);
        }
        // A post from the *other* street at a corner can lie inside a
        // waiting area even though this segment's own sidewalk is clear.
        std::erase_if(routes, [&](const WalkRoute& path) {
            if (!path.period)
                return false;
            float width = path.walkers > 1 ? 1.34f : .68f;
            for (auto pole : poles) {
                auto d = pole - path.start;
                if (std::abs(cross(d, path.axis)) > width)
                    continue;
                auto t = dot(d, path.axis);
                if (t > -.66f && t < path.length + .66f)
                    return true;
            }
            return false;
        });
    }
};
BayMobility::BayMobility() = default;
BayMobility::~BayMobility() = default;
void BayMobility::prepare(const District& district, const BayStreets& streets, Terrain terrain) {
    cache.reset();
    if (streets.size() == 0 || terrain.bay.size() != resolution * resolution)
        return;
    auto data = std::make_unique<Cache>();
    if (!data->lots.build(district))
        return;
    Network(streets, data->lots, terrain, data->plan).build();
    data->plan.reserveLanes(data->lots);
    cache = std::move(data);
}
void BayMobility::sample(const BayStreets& streets, const bay::RoadMap& roads, const Frame& frame,
                         Terrain terrain, uint32_t firstStreetModel, std::vector<Vehicle>& out) {
    if (!cache)
        return;
    cache->routes.clear();
    if (frame.site.w != 1.f || !std::isfinite(frame.forwardTime.w) || !std::isfinite(frame.eye.y) ||
        !std::isfinite(frame.site.x) || !std::isfinite(frame.site.y) ||
        terrain.bay.size() != resolution * resolution || cache->plan.control.size() != 2 * streets.size())
        return;
    Point eye{frame.site.x, frame.site.y};
    float agl = frame.eye.y - ground(terrain, eye);
    if (agl < -12 || agl > 1640)
        return;
    for (auto& bin : cache->bins)
        bin.clear();
    View view{
        frame, terrain, eye, agl, frame.forwardTime.w, cache->bins, std::min(1660.f, 984.f + .43f * agl)};
    for (const auto& leg : cache->plan.legs)
        view.drive(cache->plan, leg);
    if (!roads.empty())
        cache->fixtures(streets, roads, view);
    view.emit(cache->taken, firstStreetModel, out);
}
void BayMobility::walkers(const Frame& frame, Terrain terrain, std::vector<Pedestrian>& out,
                          PedestrianCounts& counts) {
    if (cache)
        cache->people.sampleBay(cache->routes, frame, terrain, out, counts);
    else {
        out.clear();
        counts.fill(0);
    }
}
} // namespace frog
