#include "vector_internal.hpp"

namespace frog::vector_tile {
namespace {
constexpr uint32_t rail = 1, motorway = 2, foot = 4, rampBegin = 8, rampEnd = 16;
constexpr size_t maxCandidates = maxBridgeSpans * 4;
Vertex operator+(Vertex a, Vertex b) {
    return {a.x + b.x, a.y + b.y};
}
Vertex operator-(Vertex a, Vertex b) {
    return {a.x - b.x, a.y - b.y};
}
Vertex operator*(Vertex a, double t) {
    return {a.x * t, a.y * t};
}
double dot(Vertex a, Vertex b) {
    return a.x * b.x + a.y * b.y;
}
double length(Vertex a) {
    return std::sqrt(dot(a, a));
}

// Clip centrelines to the tile. Polygon ownership across a buffer works for
// buildings, but very long roads can cross many pages.
bool clip(Vertex& a, Vertex& b) {
    auto delta = b - a;
    double lo = 0, hi = 1;
    auto axis = [&](double p, double d) {
        if (!d)
            return p >= 0 && p < side;
        double one = -p / d, two = (side - p) / d;
        lo = std::max(lo, std::min(one, two));
        hi = std::min(hi, std::max(one, two));
        return lo < hi;
    };
    if (!axis(a.x, delta.x) || !axis(a.y, delta.y))
        return false;
    b = a + delta * hi;
    a = a + delta * lo;
    return true;
}
using Deck = TileBuilder::Deck;

// Distances along the line, measured in metres from each end. A road over
// water owns its span and up to 18 m of dry approach beyond either shore.
struct Reach {
    double fromBegin{}, fromEnd{}, metres{};
};
Reach crossing(TileBuilder& builder, const Deck& d) {
    Vertex v = d.finish - d.start;
    double pixels = length(v), metres = pixels * builder.metresPerPixel();
    int count = std::max(1, int(std::ceil(pixels)));
    builder.charge(count);
    Reach reach{0, 0, metres};
    for (int i = 0; i < count; i++) {
        double t = (i + .5) / count;
        if (builder.waterAt(d.start + v * t) < 96)
            continue;
        if (!reach.fromEnd)
            reach.fromEnd = (1. - t) * metres + 18.;
        reach.fromBegin = t * metres + 18.;
    }
    return reach;
}
bool onDeck(const Deck& way, const Deck& deck, double pitch) {
    if (way.layer != deck.layer)
        return false;
    auto a = deck.finish - deck.start, b = way.finish - way.start;
    auto delta = (way.start + way.finish) * .5 - deck.start;
    double square = dot(a, a);
    double t = dot(delta, a) / square;
    if (t < -.03 || t > 1.03 || dot(b, b) > 1.8 * square)
        return false;
    double lateral = length(delta - a * t) * pitch;
    double facing = dot(a, b);
    return lateral <= .55 * deck.width && facing * facing > .72 * square * dot(b, b);
}
} // namespace

void TileBuilder::bridgePath(const Attributes& a, std::span<const Vertex> path) {
    auto k = a.kind;
    uint32_t flags = 0;
    float width;
    if (k == "rail" || k == "transit") {
        flags = rail;
        width = 4.8f;
    } else if (k == "motorway" || k == "trunk") {
        flags = motorway;
        width = a.oneWay ? 12.4f : 19.f;
    } else if (k == "primary")
        width = a.oneWay ? 10.f : 18.f;
    else if (k == "secondary" || k == "bridge")
        width = a.oneWay ? 9.f : 15.f;
    else if (k == "tertiary" || k == "minor")
        width = a.oneWay ? 6.8f : 10.f;
    else if (k == "service" || k == "track")
        width = 5.f;
    else if (k == "path" && a.detail != "steps" && a.detail != "platform") {
        flags = foot;
        width = a.detail == "pedestrian" ? 5.4f : 3.1f;
    } else
        return;
    // Fit almost straight runs with a bounded look-ahead. Retain bends and
    // endpoints to let the renderer join decks shared by adjacent features.
    double tolerance = std::min(1.2, .11 * width) / metresPerPixel();
    for (size_t i = 0; i + 1 < path.size() && ways.size() < maxCandidates;) {
        size_t j = i + 1;
        while (j + 1 < path.size() && j - i < 10) {
            Vertex d = path[j + 1] - path[i];
            double sq = dot(d, d);
            if (sq == 0)
                break;
            bool fits = true;
            for (size_t k = i + 1; k <= j; k++) {
                double t = dot(path[k] - path[i], d) / sq;
                auto difference = path[k] - (path[i] + d * t);
                if (t < 0 || t > 1 || dot(difference, difference) > tolerance * tolerance) {
                    fits = false;
                    break;
                }
            }
            if (!fits)
                break;
            ++j;
        }
        Vertex begin = path[i], end = path[j];
        if (clip(begin, end) && length(end - begin) * metresPerPixel() >= .6)
            ways.push_back({begin, end, width, std::max(a.layerIndex, 1), flags});
        i = j;
    }
}

// A single bridge polygon often contains several roads, bicycle lanes and
// footpaths. Fit a deck through the area-weighted principal axis. Five
// cross-sections estimate the typical width, ignoring flared approaches.
void TileBuilder::bridgeOutline(const Attributes& attrs, std::span<const Vertex> ring) {
    if (decks.size() >= 256 || ring.size() > 1024)
        return;
    Vertex base = ring.front(), p = ring.back() - base, center{};
    double sum = 0, xx = 0, yy = 0, xy = 0;
    for (auto v : ring) {
        auto q = v - base;
        double w = p.x * q.y - p.y * q.x;
        sum += w;
        center = center + (p + q) * w;
        xx += w * (p.x * p.x + p.x * q.x + q.x * q.x);
        yy += w * (p.y * p.y + p.y * q.y + q.y * q.y);
        xy += w * (2 * p.x * p.y + p.x * q.y + p.y * q.x + 2 * q.x * q.y);
        p = q;
    }
    if (sum < 1e-6)
        return;
    center = center * (1. / (3. * sum));
    double angle = .5 * std::atan2(xy - 12. * sum * center.x * center.y,
                                   xx - yy - 6. * sum * (center.x * center.x - center.y * center.y));
    Vertex u{std::cos(angle), std::sin(angle)}, v{-u.y, u.x};
    double west = 1e6, east = -west;
    for (auto q : ring) {
        double t = dot(q - base, u);
        west = std::min(west, t);
        east = std::max(east, t);
    }
    if ((east - west) * metresPerPixel() < 9.)
        return;
    std::array<double, 5> width{}, middle{};
    for (int i = 0; i < 5; i++) {
        double station = west + (east - west) * (.14 + .18 * i);
        double lo = 1e6, hi = -lo;
        p = ring.back() - base;
        for (auto x : ring) {
            auto q = x - base;
            double a = dot(p, u), b = dot(q, u);
            if ((a > station) != (b > station)) {
                double y = dot(p + (q - p) * ((station - a) / (b - a)), v);
                lo = std::min(lo, y);
                hi = std::max(hi, y);
            }
            p = q;
        }
        if (hi <= lo)
            return;
        width[i] = (hi - lo) * metresPerPixel();
        middle[i] = .5 * (lo + hi);
    }
    std::sort(width.begin(), width.end());
    std::sort(middle.begin(), middle.end());
    if (width[2] < 2 || width[2] > 55 || (east - west) * metresPerPixel() < width[2] * 1.8 ||
        (middle.back() - middle.front()) * metresPerPixel() > width[2] * .5)
        return;
    Vertex begin = base + u * west + v * middle[2], end = base + u * east + v * middle[2];
    if (clip(begin, end) && length(end - begin) * metresPerPixel() >= .6)
        decks.push_back(
            {begin, end, float(width[2]), std::max(1, attrs.layerIndex), width[2] < 6 ? foot : 0});
}

void TileBuilder::finishBridges() {
    // Wait until every layer is rasterized. MVT does not require water to
    // precede roads. Only form a deck where the way actually crosses water.
    if (decks.empty() && ways.empty())
        return;
    std::erase_if(decks, [&](const Deck& d) { return !crossing(*this, d).fromBegin; });
    // Carry the approach length around bends in both directions. Adjoining
    // segments are consecutive within each source line string.
    std::vector<Reach> reach;
    reach.reserve(ways.size());
    for (const auto& d : ways)
        reach.push_back(crossing(*this, d));
    auto joined = [&](size_t i) {
        return ways[i - 1].finish == ways[i].start && ways[i - 1].layer == ways[i].layer &&
               ways[i - 1].flags == ways[i].flags;
    };
    for (size_t i = 1; i < ways.size(); i++)
        if (joined(i))
            reach[i].fromBegin = std::max(reach[i].fromBegin, reach[i - 1].fromBegin - reach[i - 1].metres);
    for (size_t i = ways.size(); i > 1; --i)
        if (joined(i - 1))
            reach[i - 2].fromEnd = std::max(reach[i - 2].fromEnd, reach[i - 1].fromEnd - reach[i - 1].metres);
    std::vector<Deck> spans;
    auto add = [&](const Deck& d) {
        for (auto& deck : decks)
            if (onDeck(d, deck, metresPerPixel())) {
                if (!(d.flags & foot))
                    deck.flags = (deck.flags & ~foot) | d.flags;
                return;
            }
        spans.push_back(d);
    };
    for (size_t i = 0; i < ways.size(); i++) {
        auto d = ways[i];
        auto r = reach[i];
        if (r.fromBegin + r.fromEnd >= r.metres) {
            add(d);
            continue;
        }
        auto v = (d.finish - d.start) * (1. / r.metres);
        if (r.fromBegin >= .6) {
            d.finish = d.start + v * r.fromBegin;
            add(d);
        }
        if (r.fromEnd >= .6) {
            d.finish = ways[i].finish;
            d.start = d.finish - v * r.fromEnd;
            add(d);
        }
    }
    auto rank = [](const Deck& a) { return length(a.finish - a.start) * a.width; };
    if (spans.size() + decks.size() > maxBridgeSpans) {
        size_t n = maxBridgeSpans - decks.size();
        std::partial_sort(spans.begin(), spans.begin() + n, spans.end(),
                          [&](const Deck& a, const Deck& b) { return rank(a) > rank(b); });
        spans.resize(n);
    }
    decks.insert(decks.end(), spans.begin(), spans.end());
    // Never slope down at a bend, a busy junction or a tile cut. Quantize
    // shared coordinates to a quarter texel for independently mapped ways.
    auto key = [](Vertex p, int layer) {
        return (layer << 24) | (int(std::round(4 * p.x)) << 12) | int(std::round(4 * p.y));
    };
    std::vector<int> ends;
    ends.reserve(2 * decks.size());
    for (const auto& d : decks) {
        ends.push_back(key(d.start, d.layer));
        ends.push_back(key(d.finish, d.layer));
    }
    std::sort(ends.begin(), ends.end());
    auto dry = [&](Vertex p, int layer) {
        if (std::min({p.x, p.y, side - p.x, side - p.y}) <= .25 || waterAt(p) >= 96)
            return false;
        auto [a, b] = std::equal_range(ends.begin(), ends.end(), key(p, layer));
        return b - a == 1;
    };
    out.bridges.reserve(decks.size());
    for (auto& d : decks) {
        if (dry(d.start, d.layer))
            d.flags |= rampBegin;
        if (dry(d.finish, d.layer))
            d.flags |= rampEnd;
        float clearance = 7.f + 5.f * (d.layer - 1);
        out.bridges.push_back({local(d.start), local(d.finish), d.width, clearance, d.layer, d.flags});
    }
}
} // namespace frog::vector_tile
