#include "quays.hpp"
#include "city_stream.hpp"
#include <algorithm>
#include <bit>
#include <cstring>

namespace frog {
namespace {
constexpr int n = vectorGroundSide;
constexpr float horizon = 3500.f, quayEdge = 2.55f, pontoonEdge = .87f;

struct V {
    float x, z;
    V operator+(V v) const { return {x + v.x, z + v.z}; }
    V operator-(V v) const { return {x - v.x, z - v.z}; }
    V operator*(float k) const { return {x * k, z * k}; }
    float dot(V v) const { return x * v.x + z * v.z; }
    float size() const { return std::sqrt(dot(*this)); }
    V unit() const { return *this * (1.f / std::max(.0001f, size())); }
    V normal() const { return {z, -x}; }
    bool operator==(const V&) const = default;
};
struct Bank {
    V a, b, ma, mb; // coastline, mitres towards water
    float station, depthA, depthB;
    bool moored{};
};
enum City { Paris, London, Tokyo, Manhattan, Outside };

// These corridors select engineered banks in the central reaches only.
// They do not trace geometry. All lateral positions come from the water
// union, including the different branches around islands.
City district(Geo p) {
    if (std::abs(p.lat - 48.855) < .034 && std::abs(p.lon - 2.328) < .08)
        return Paris;
    if (std::abs(p.lat - 51.502) < .037 && std::abs(p.lon + .102) < .082)
        return London;
    if (std::abs(p.lat - 35.681) < .054 && std::abs(p.lon - 139.789) < .048)
        return Tokyo;
    if (std::abs(p.lat - 40.732) < .06 && std::abs(p.lon + 74.) < .052)
        return Manhattan;
    return Outside;
}
bool waterfront(City city, double lat, double lon) {
    switch (city) {
    case Paris:
        return lat > 48.835 && lat < 48.866 && lon > 2.267 && lon < 2.392;
    case London:
        return lat > 51.482 && lat < (lon < -.13 ? 51.497 : 51.513) && lon > -.165 && lon < -.045;
    case Tokyo:
        return lat > 35.646 && lat < 35.718 && lon > 139.761 && lon < 139.822;
    case Manhattan:
        return lat > 40.692 && lat < 40.78 && lon > -74.03 && lon < (lat > 40.76 ? -73.985 : -73.958);
    default:
        return false;
    }
}

struct BankPage {
    TileKey key{};
    uint16_t neighbours{};
    City city = Outside;
    std::vector<Bank> banks;
};
using Neighbours = std::array<const VectorTile*, 9>;

// A cell belongs to the page holding its NW sample. The extra row and
// column come from the next page, never an assumed strip of dry land.
// A second sample beyond each edge makes the tangent at a shared vertex
// identical on both pages, even when their polylines simplify differently.
struct Tracer {
    static constexpr int stride = n + 4;
    std::array<uint8_t, stride * stride> pixels;
    std::array<uint8_t, n * n> cells;
    std::vector<int> occupied;
    std::vector<V> path, knots;

    float water(int x, int y) const { return pixels[(y + 2) * stride + x + 2]; }
    float wet(V p) const {
        int x = std::min(n, int(std::floor(p.x))), y = std::min(n, int(std::floor(p.z)));
        float t = p.x - x;
        return std::lerp(std::lerp(water(x, y), water(x + 1, y), t),
                         std::lerp(water(x, y + 1), water(x + 1, y + 1), t), p.z - y);
    }
    void load(const Neighbours& pages) {
        for (int y = -2; y < n + 2; ++y) {
            int row = y < 0 ? 0 : y < n ? 1 : 2;
            for (int col = 0; col < 3; ++col) {
                const auto* p = pages[row * 3 + col];
                int first = col == 0 ? -2 : col == 1 ? 0 : n, last = col == 0 ? 0 : col == 1 ? n : n + 2;
                auto* dst = pixels.data() + (y + 2) * stride + first + 2;
                if (p) {
                    auto* src = p->ground.data() + 4 * (((y + n) % n) * n + ((first + n) % n)) + 1;
                    for (int j = 0; j < last - first; ++j)
                        dst[j] = src[j * 4];
                } else {
                    // With a missing diagonal, continue the neighbouring
                    // row or column through the corner before clamping.
                    auto* across = pages[3 + col];
                    auto* down = pages[row * 3 + 1];
                    auto* source = across ? across : down ? down : pages[4];
                    int z = down && !across ? (y + n) % n : std::clamp(y, 0, n - 1);
                    auto* src = source->ground.data() + 4 * z * n + 1;
                    for (int x = first; x < last; ++x)
                        dst[x - first] = src[4 * (across ? (x + n) % n : std::clamp(x, 0, n - 1))];
                }
            }
        }
    }
    // Edges run clockwise from the north side. Enter on a dry-to-wet
    // transition and leave at the next wet-to-dry one. At diagonal
    // saddles this keeps the two wet corners separate.
    static constexpr V corners[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    V crossing(int x, int y, int edge) const {
        V a = corners[edge], b = corners[(edge + 1) & 3];
        float u = water(x + int(a.x), y + int(a.z)), v = water(x + int(b.x), y + int(b.z));
        return V{float(x), float(y)} + a + (b - a) * ((127.5f - u) / (v - u));
    }
    void walk(int x, int y, int edge) {
        path.clear();
        path.push_back(crossing(x, y, edge));
        constexpr int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
        while (x >= 0 && x < n && y >= 0 && y < n) {
            auto& cell = cells[y * n + x];
            if (!(cell & (1 << edge)))
                break;
            cell &= uint8_t(~(1 << edge));
            do {
                edge = (edge + 1) & 3;
            } while (cell & (16 << ((edge + 1) & 3)));
            path.push_back(crossing(x, y, edge));
            x += dx[edge];
            y += dy[edge];
            edge ^= 2;
        }
    }

    void simplify() {
        // Bound both chord error and length. Suppress the stair stepping
        // of a nearly straight wall without cutting across a basin mouth.
        knots.clear();
        knots.push_back(path.front());
        for (size_t a = 0; a + 1 < path.size();) {
            size_t b = a + 1;
            for (; b + 1 < path.size() && b - a < 14; ++b) {
                V delta = path[b + 1] - path[a];
                V normal = delta.normal();
                float error = 0;
                for (size_t i = a + 1; i <= b; ++i)
                    error = std::max(error, std::abs(normal.dot(path[i] - path[a])));
                if (error > .165f * delta.size() || delta.size() < .2f)
                    break;
            }
            knots.push_back(path[b]);
            a = b;
        }
    }
    V mitre(size_t i) const {
        size_t end = knots.size() - 1;
        V p = knots[i];
        if ((i == 0 || i == end) && knots.front() != knots.back()) {
            V x{1, 0}, z{0, 1};
            return V{wet(p + x) - wet(p - x), wet(p + z) - wet(p - z)}.unit();
        }
        V before = p - knots[i ? i - 1 : end - 1], after = knots[i < end ? i + 1 : 1] - p;
        V a = before.unit(), b = after.unit();
        return (a + b).normal() * (1.f / std::max(.84f, 1.f + a.dot(b)));
    }
    V join(size_t i, float pitch) const {
        size_t end = knots.size() - 1;
        V m = mitre(i);
        if ((i == 0 || i == end) && knots.front() != knots.back())
            return m;
        // Intersect each neighbouring mitre with this one. Limit the
        // extrusion to just short of that point on tight inside turns.
        float scale = 1.f;
        for (size_t j : {i ? i - 1 : end - 1, i < end ? i + 1 : 1}) {
            V other = mitre(j);
            float sine = std::abs(m.normal().dot(other));
            if (sine < .001f)
                continue;
            float room = std::abs((knots[i] - knots[j]).normal().dot(other)) * pitch;
            scale = std::min(scale, .88f * room / (4.1f * sine));
        }
        return m * scale;
    }

    void add(BankPage& out, const Neighbours& pages) {
        const auto& tile = *pages[4];
        if (path.size() < 2 || (path.front() == path.back() && path.size() < 28))
            return;
        simplify();
        const double step = 360. * rad / (1 << cityZoom), s = std::sin(tile.origin.lat * rad);
        double parallel = radius * rad * std::cos(tile.origin.lat * rad);
        auto local = [&](V p) {
            double t = (p.z + .5) / n - .5;
            // Second order inverse Mercator, as in the vector decoder.
            return V{float(tile.span * ((p.x + .5) / n - .5)),
                     float(tile.span * t * (1. + .5 * step * s * t))};
        };
        float station = 0, pitch = float(tile.span / n);
        struct Sample {
            bool open, built;
        };
        auto sample = [&](V q) {
            int x = int(std::floor(q.x + .5f)), y = int(std::floor(q.z + .5f));
            auto* page = pages[(y < 0 ? 0 : y < n ? 3 : 6) + (x < 0 ? 0 : x < n ? 1 : 2)];
            if (!page) {
                page = &tile;
                x = std::clamp(x, 0, n - 1);
                y = std::clamp(y, 0, n - 1);
            }
            int k = ((y + n) % n) * n + (x + n) % n;
            const auto* rgba = &page->ground[4 * k];
            // A blue byte can also be contributed by a park or wooded
            // bank. The independent channel mask survives overlapping land.
            bool open = page->channels.empty() ? rgba[1] > 170 && rgba[2] != 163 : page->channels[k] > 170;
            return Sample{open,
                          rgba[0] > 165 || (page->surface.size() == n * n && (page->surface[k] >> 21))};
        };
        // A single width at a shared vertex makes the back edge of the walk
        // taper around roads and ferry terminals instead of forming steps.
        auto depth = [&](V p, V m) {
            float limit = out.city == Paris ? 3.5f : 4.f;
            for (float d = 1.8f; d < limit; d += .84f)
                if (sample(p - m * (d / pitch)).built)
                    return d;
            return limit;
        };
        V a = local(knots.front()), ma = join(0, pitch);
        float da = depth(knots.front(), ma);
        for (size_t i = 1; i < knots.size(); ++i) {
            V b = local(knots[i]), mb = join(i, pitch);
            float db = depth(knots[i], mb);
            V mid = (a + b) * .5f;
            float len = (b - a).size();
            V p = (knots[i] + knots[i - 1]) * .5f, normal = (b - a).normal().unit();
            if (len > .08f && sample(p + normal * (14.f / pitch)).open &&
                waterfront(out.city, tile.origin.lat - mid.z / (radius * rad),
                           tile.origin.lon + mid.x / parallel))
                out.banks.push_back({a, b, ma, mb, station, da, db});
            a = b;
            ma = mb;
            da = db;
            station += len;
        }
    }
    // A few elongated footprints in the source are moored terminals.
    // Give their actual outline a flotation collar, without growing a
    // rectangular landing over the channel or across an adjacent pier.
    void landings(BankPage& out, const VectorTile& tile) {
        float scale = n / float(tile.span);
        auto wetPoint = [&](V p) {
            V pixel = p * scale + V{n * .5f - .5f, n * .5f - .5f};
            return pixel.x >= 0.f && pixel.z >= 0.f && pixel.x < n && pixel.z < n && wet(pixel) >= 160.f;
        };
        for (auto& b : tile.buildings) {
            if (b.base > 0 || b.center.y > 6.2f || b.axes.z < 6 || b.axes.z > 64 || b.axes.w < 1.5f ||
                b.axes.w > 12 || b.count < 4 || b.count > 64 ||
                size_t(b.first) + b.count > tile.points.size())
                continue;
            V center{b.center.x, b.center.z};
            if (!wetPoint(center) ||
                !waterfront(out.city, tile.origin.lat - center.z / (radius * rad),
                            tile.origin.lon + center.x / tile.span * (360. / (1 << cityZoom))))
                continue;
            knots.clear();
            for (auto p : std::span(tile.points).subspan(b.first, b.count)) {
                V q{p.x, p.z};
                if (!wetPoint(q * .7f + center * .3f))
                    break;
                knots.push_back(q);
            }
            if (knots.size() != b.count)
                continue;
            knots.push_back(knots.front());
            float u = 0;
            for (size_t i = 1; i < knots.size(); ++i) {
                float len = (knots[i] - knots[i - 1]).size();
                if (len < .05f)
                    continue;
                out.banks.push_back({knots[i - 1], knots[i], join(i - 1, 4.f), join(i, 4.f), u, 0, 0, true});
                u += len;
            }
        }
    }

    void build(BankPage& out, const Neighbours& pages) {
        out.banks.clear();
        auto& tile = *pages[4];
        if (!(tile.span > 0))
            return;
        out.city = district(tile.origin);
        if (out.city == Outside)
            return;
        load(pages);
        occupied.clear();
        for (int y = 0; y < n; ++y) {
            auto* row = pixels.data() + (y + 2) * stride + 2;
            // Eight simultaneous sign tests skip most of a city page.
            // memcpy permits the unaligned reads at the right corners.
            auto word = [](const uint8_t* src) {
                uint64_t value;
                std::memcpy(&value, src, sizeof(value));
                return value;
            };
            static_assert(n % 8 == 0);
            for (int k = 0; k < n; k += 8) {
                auto a = word(row + k), b = word(row + k + stride);
                uint64_t flips = (a ^ b) | (a ^ word(row + k + 1)) | (b ^ word(row + k + stride + 1));
                if (!(flips & 0x8080808080808080ULL))
                    continue;
                for (int x = k; x < k + 8; ++x) {
                    int w = (row[x] >> 7) | ((row[x + 1] >> 7) << 1) | ((row[x + 1 + stride] >> 7) << 2) |
                            ((row[x + stride] >> 7) << 3);
                    int in = ((w >> 1) | (w << 3)) & ~w & 15;
                    if (!in)
                        continue;
                    cells[y * n + x] = uint8_t((w << 4) | in);
                    occupied.push_back(y * n + x);
                }
            }
            if (occupied.size() > 8192)
                return; // Bound work on pathological masks.
        }
        // Open runs first, followed by any complete interior rings.
        for (int pass = 0; pass < 2; ++pass)
            for (int k : occupied) {
                int x = k % n, y = k / n;
                unsigned start =
                    pass ? 15u
                         : unsigned((y == 0) | ((x == n - 1) << 1) | ((y == n - 1) << 2) | ((x == 0) << 3));
                while (unsigned entry = cells[k] & start) {
                    walk(x, y, std::countr_zero(entry));
                    add(out, pages);
                }
            }
        landings(out, tile);
    }
};

// Same material order as quay.vert. Cap stones, ledges, fenders and
// posts are solids, so they also appear in the mirror and shadow passes.
enum Finish { Masonry, Coping, Iron, Rail, Step, Timber, Lantern, Pontoon, Enamel, Shaft, LampTop, Hood };
struct Draw {
    std::span<Quay> out;
    uint32_t count{};
    City city{};
    float fade{};

    void block(V a, V b, V ma, V mb, float front, float back, float y0, float y1, float u, Finish finish) {
        if (count >= out.size())
            return;
        auto line = [&](float d) {
            V p = a + ma * d, q = b + mb * d;
            return Float4{p.x, p.z, q.x, q.z};
        };
        out[count++] = {
            line(front), line(back), {y0 * fade, y1 * fade, u, float(int(city) + 4 * int(finish))}};
    }

    void draw(const Bank& e, Float4 tr, const Frame& f, float top) {
        auto point = [&](V p) { return V{tr.x + p.x * tr.z, tr.y + p.z}; };
        V a = point(e.a), b = point(e.b), delta = b - a;
        V mid = (a + b) * .5f - V{f.site.x, f.site.y};
        float d2 = mid.dot(mid) + f.eye.y * f.eye.y;
        if (d2 > horizon * horizon)
            return;
        float len = delta.size();
        if (d2 > 120.f * 120.f) {
            auto dot = [&](Float4 basis) { return mid.x * basis.x + mid.z * basis.z - f.eye.y * basis.y; };
            float z = dot(f.forwardTime), r = 26.f + len * .55f;
            if (z < -r || std::abs(dot(f.rightTan)) > std::max(0.f, z) * f.rightTan.w + 2 * r)
                return;
        }
        fade = tr.w * std::clamp((horizon * horizon - d2) * (1.f / 3900000.f), 0.f, 1.f);
        float edge = e.moored ? pontoonEdge : quayEdge;
        auto course = [&](float front, float rear, float low, float high, Finish finish) {
            block(a, b, e.ma, e.mb, front, rear, low, high, e.station, finish);
        };
        V dir = delta * (1.f / len), normal = dir.normal();
        auto repeat = [&](float period, float phase, auto body) {
            float first = phase - e.station;
            first -= std::floor(first / period) * period;
            for (float u = first; u < len; u += period) {
                V p = a + dir * u + (e.ma + (e.mb - e.ma) * (u / len)) * edge;
                auto post = [&](float width, float depth, float offset, float low, float high, Finish finish,
                                float shift = 0.f) {
                    V d = dir * (.5f * width), center = p + dir * shift;
                    block(center - d, center + d, normal, normal, offset + depth * .5f, offset - depth * .5f,
                          low, high, e.station + u, finish);
                };
                body(post);
            }
        };
        if (e.moored) {
            if (d2 > 1650.f * 1650.f || len < .05f)
                return;
            course(edge, -.24f, -.86f, .86f, Pontoon);
            course(edge + .08f, -.14f, .78f, .96f, Enamel);
            course(edge + .12f, edge - .07f, .43f, .61f, Iron);
            if (d2 < 550.f * 550.f) {
                course(edge - .12f, edge - .176f, 1.83f, 1.9f, Enamel);
                course(edge - .13f, edge - .16f, 1.35f, 1.39f, Enamel);
                repeat(2.25f, .5f, [&](auto post) { post(.061f, .066f, -.145f, .92f, 1.86f, Enamel); });
                repeat(5.5f, 1.1f, [&](auto post) { post(.21f, .24f, .121f, .04f, .84f, Iron); });
            }
            return;
        }
        V rearA = a - e.ma * e.depthA, rearB = b - e.mb * e.depthB;
        V frontA = a + e.ma * edge, frontB = b + e.mb * edge;
        if (count >= out.size())
            return;
        out[count++] = {{frontA.x, frontA.z, frontB.x, frontB.z},
                        {rearA.x, rearA.z, rearB.x, rearB.z},
                        {-1.6f * fade, top * fade, e.station, float(city)}};
        if (city == London)
            course(edge - .16f, edge - .73f, top, top + .85f, Masonry);
        // One repeat distance for each local promenade. Keep the lantern
        // itself through the long-range pass, where the masonry and posts
        // no longer subtend a pixel. Spacing also drives the pools in quay.frag.
        constexpr float spacing[] = {38.f, 34.5f, 32.f, 25.2f};
        float period = spacing[city];
        repeat(period, 2.7f, [&](auto post) {
            bool far = d2 > 840.f * 840.f;
            bool hidden = d2 > 1420.f * 1420.f;
            if (city == London && far) {
                if (!hidden)
                    post(.17f, .17f, -.29f, top + .85f, top + 4.64f, Shaft);
                post(.52f, .52f, -.29f, top + 4.63f, top + 5.14f, Lantern);
                return;
            }
            if (city == London) {
                post(.53f, .53f, -.29f, top + 1.19f, top + 1.28f, Iron);
                post(.49f, .49f, -.29f, top + 1.27f, top + 1.55f, Shaft);
                post(.49f, .49f, -.29f, top + 1.53f, top + 1.61f, Iron);
                post(.27f, .27f, -.29f, top + 1.6f, top + 2.23f, Shaft);
                post(.29f, .29f, -.29f, top + 2.22f, top + 2.31f, Iron);
                post(.15f, .15f, -.29f, top + 2.29f, top + 4.58f, Shaft);
                post(.41f, .41f, -.29f, top + 4.47f, top + 4.64f, Iron);
                post(.52f, .52f, -.29f, top + 4.63f, top + 4.91f, Lantern);
                post(.52f, .52f, -.29f, top + 4.91f, top + 5.14f, LampTop);
                post(.31f, .31f, -.29f, top + 5.12f, top + 5.25f, Iron);
            }
            if (city == Manhattan) {
                // Battery Park City. Square stone plinth, fluted iron
                // standard, acorn glass and a shallow metal cap.
                if (!hidden) {
                    post(.78f, .77f, -.26f, top + .04f, top + .82f, Coping);
                    post(.131f, .131f, -.26f, top + .81f, top + 3.54f, Shaft);
                }
                if (!far) {
                    post(.53f, .53f, -.26f, top + .82f, top + .93f, Iron);
                    post(.34f, .34f, -.26f, top + .92f, top + 1.44f, Shaft);
                    post(.39f, .39f, -.26f, top + 1.43f, top + 1.51f, Shaft);
                    post(.21f, .21f, -.26f, top + 1.51f, top + 1.73f, Shaft);
                    post(.245f, .245f, -.26f, top + 3.39f, top + 3.55f, Shaft);
                    post(.51f, .51f, -.26f, top + 4.1f, top + 4.25f, Hood);
                    post(.08f, .08f, -.26f, top + 4.24f, top + 4.34f, Shaft);
                }
                post(.48f, .48f, -.26f, top + 3.54f, top + 4.11f, Lantern);
            } else if (city == Paris) {
                // Set the Paris lamps back to keep the low working edge clear.
                if (!hidden)
                    post(.14f, .14f, -2.17f, top + .04f, top + 3.76f, Shaft);
                if (!far) {
                    post(.39f, .39f, -2.17f, top + .04f, top + .67f, Shaft);
                    post(.25f, .25f, -2.17f, top + .66f, top + .92f, Shaft);
                    post(.23f, .23f, -2.17f, top + 3.43f, top + 3.77f, Shaft);
                    post(.59f, .59f, -2.17f, top + 4.26f, top + 4.47f, Hood);
                    post(.061f, .061f, -2.17f, top + 4.46f, top + 4.59f, Shaft);
                }
                post(.53f, .53f, -2.17f, top + 3.75f, top + 4.27f, Lantern);
            } else if (city == Tokyo) {
                // Low, hooded path lights, inside the Sumida guardrail.
                if (!hidden)
                    post(.179f, .179f, -.76f, top + .04f, top + .91f, Shaft);
                if (!far)
                    post(.29f, .29f, -.76f, top + 1.062f, top + 1.12f, Iron);
                post(.26f, .26f, -.76f, top + .90f, top + 1.07f, Lantern);
            }
        });
        if (d2 > 1700.f * 1700.f)
            return;
        course(edge + .13f, edge - .63f, top - .29f, top + .072f, Coping);
        if (city == Paris && std::min(e.depthA, e.depthB) > 2.5f) {
            block(rearA, rearB, e.ma, e.mb, .24f, -.34f, top - .33f, top + .98f, e.station, Masonry);
            block(rearA, rearB, e.ma, e.mb, .31f, -.41f, top + .92f, top + 1.14f, e.station, Coping);
        } else if (city == Paris || city == Tokyo)
            block(rearA, rearB, e.ma, e.mb, .31f, -.02f, top - .32f, top + .18f, e.station, Step);
        if (city == London) {
            course(edge - .045f, edge - .83f, top + .81f, top + 1.025f, Coping);
            course(edge + .18f, edge - .13f, top - .81f, top - .58f, Coping);
        } else if (city == Tokyo) {
            course(edge + .89f, edge - .15f, -.62f, .54f, Step);
            course(edge + .47f, edge - .18f, .51f, .99f, Step);
        }
        if (d2 > 840.f * 840.f)
            return;
        if (city == London) {
            repeat(11.5f, 2.7f, [&](auto post) {
                post(.84f, .92f, -.28f, top - .74f, top + 1.08f, Masonry);
                post(.96f, 1.02f, -.28f, top + .96f, top + 1.21f, Coping);
            });
        } else if (city == Paris) {
            repeat(17.f, 4.2f, [&](auto post) {
                post(.63f, .46f, -.4f, top + .05f, top + .15f, Iron);
                post(.32f, .32f, -.4f, top + .13f, top + .52f, Shaft);
                post(.53f, .38f, -.4f, top + .5f, top + .63f, Iron);
            });
        } else {
            course(edge - .18f, edge - .29f, top + 1.08f, top + 1.17f, Rail);
            course(edge - .215f, edge - .265f, top + .53f, top + .59f, Iron);
            repeat(2.35f, 1.2f, [&](auto post) {
                post(.089f, .09f, -.23f, top + .055f, top + 1.125f, Iron);
                if (d2 < 160.f * 160.f)
                    post(.208f, .19f, -.23f, top + .067f, top + .135f, Iron);
            });
            if (d2 < 320.f * 320.f) {
                course(edge - .215f, edge - .265f, top + .23f, top + .29f, Iron);
                course(edge - .215f, edge - .265f, top + .818f, top + .858f, Iron);
            }
        }
        if (city != Tokyo && d2 < 370.f * 370.f) {
            // Escape ladders are tucked between the fenders, with both
            // handholds anchored into the top of the coping.
            repeat(city == London  ? 46.f
                   : city == Paris ? 46.4f
                                   : 44.8f,
                   9.f, [&](auto post) {
                       for (float shift : {-.24f, .24f}) {
                           post(.059f, .066f, .177f, -.13f, top + .23f, Iron, shift);
                           post(.065f, .39f, .012f, top + .057f, top + .23f, Iron, shift);
                       }
                       for (float h = top - .08f; h > 0.f; h -= .32f)
                           post(.51f, .046f, .17f, h - .05f, h, Iron);
                   });
        }
        if (city == Paris || city == Manhattan)
            repeat(city == Paris ? 11.6f : 5.6f, 1.1f, [&](auto post) {
                post(.37f, .34f, .12f, -.81f, top - .4f, Timber);
                post(.39f, .38f, .12f, top - .64f, top - .49f, Iron);
            });
    }
};
} // namespace

uint32_t quayLights(std::span<const Quay> blocks, float datum, std::span<Float4> emitters) {
    uint32_t count = 0;
    for (const auto& q : blocks) {
        auto material = unsigned(q.grade.w);
        if (material / 4 != Lantern)
            continue;
        if (count == emitters.size())
            break;
        // Housings contain exactly one lantern block, even if the globe
        // and cap are both luminous. Codes below 512 belong to landmarks.
        float x = (q.ends.x + q.ends.z + q.back.x + q.back.z) * .25f;
        float z = (q.ends.y + q.ends.w + q.back.y + q.back.w) * .25f;
        float y = datum + (q.grade.x + q.grade.y) * .5f;
        emitters[count++] = {x, y, z, float(512 + material % 4)};
    }
    return count;
}

struct Quays::Cache {
    std::array<BankPage, citySlots> pagesBySlot;
    Tracer tracer;
    const BankPage* resolve(std::span<const CityEntry> entries, size_t i) {
        const auto& e = entries[i];
        size_t count = entries.size();
        Neighbours pages{};
        uint16_t mask = 0;
        for (size_t j = 0; j < count; ++j) {
            auto& other = entries[j];
            int x = other.key.x - e.key.x, z = other.key.y - e.key.y;
            if (!other.tile || other.key.z != int(cityZoom) || std::abs(x) > 1 || std::abs(z) > 1 ||
                other.tile->ground.size() != 4 * n * n)
                continue;
            int k = (z + 1) * 3 + x + 1;
            pages[k] = other.tile.get();
            mask |= uint16_t(1 << k);
        }
        if (!pages[4])
            return nullptr;
        auto& page = pagesBySlot[i];
        if (page.key != e.key || page.neighbours != mask) {
            page.key = e.key;
            page.neighbours = mask;
            tracer.build(page, pages);
        }
        return &page;
    }
};

Quays::Quays() = default;
Quays::~Quays() = default;

double Quays::floor(std::span<const CityEntry> entries, Geo at, Float4 water, double terrain) {
    if (water.y == 0 || district(at) == Outside)
        return terrain;
    if (!cache)
        cache = std::make_unique<Cache>();
    entries = entries.first(std::min(entries.size(), size_t(citySlots)));
    for (size_t i = 0; i < entries.size(); ++i) {
        const auto& e = entries[i];
        if (!e.tile || e.key.z != int(cityZoom) || e.fade < .02f)
            continue;
        const auto& centre = e.tile->origin;
        V p{float(std::remainder(at.lon - centre.lon, 360.) * radius * rad * std::cos(centre.lat * rad)),
            float((centre.lat - at.lat) * radius * rad)};
        // A mitre can project onto the next page. Visit its neighbour as
        // well so the camera does not fall through the join on tile edges.
        if (std::max(std::abs(p.x), std::abs(p.z)) > e.tile->span * .5 + 17.)
            continue;
        const auto* page = cache->resolve(entries, i);
        if (!page)
            continue;
        auto triangle = [p](V a, V b, V c) {
            auto side = [p](V u, V v) { return (v - u).normal().dot(p - u); };
            if (std::abs((b - a).normal().dot(c - a)) < .00001f)
                return false;
            float r = side(a, b), s = side(b, c), t = side(c, a);
            return std::min({r, s, t}) >= -.001f || std::max({r, s, t}) <= .001f;
        };
        for (const auto& bank : page->banks) {
            const float edge = bank.moored ? pontoonEdge : quayEdge;
            V a = bank.a + bank.ma * edge, b = bank.b + bank.mb * edge;
            V c = bank.b - bank.mb * (bank.moored ? .24f : bank.depthB);
            V d = bank.a - bank.ma * (bank.moored ? .24f : bank.depthA);
            if (triangle(a, b, c) || triangle(a, c, d)) {
                float top = bank.moored ? .96f : water.w;
                terrain = std::max(terrain, double(water.x + top * e.fade));
            }
        }
    }
    return terrain;
}

uint32_t Quays::sample(std::span<const CityEntry> entries, const CityMap& map, const Frame& frame,
                       std::span<Quay> out) {
    if (out.empty() || frame.site.w != 4.f || !map.water.y || frame.eye.y > horizon)
        return 0;
    if (!cache)
        cache = std::make_unique<Cache>();
    Draw draw{out};
    const size_t count = std::min(entries.size(), size_t(citySlots));
    for (size_t i = 0; i < count; ++i) {
        const auto& e = entries[i];
        Float4 tr = map.transform[i];
        if (!e.tile || e.key.z != int(cityZoom)) {
            cache->pagesBySlot[i].key = {};
            continue;
        }
        if (tr.w < .02f)
            continue;
        V delta{tr.x - frame.site.x, tr.y - frame.site.y};
        float reach = horizon + float(e.tile->span) * .73f;
        if (delta.dot(delta) > reach * reach)
            continue;
        const auto* page = cache->resolve(entries.first(count), i);
        if (!page)
            continue;
        draw.city = page->city;
        for (const auto& bank : page->banks)
            draw.draw(bank, tr, frame, map.water.w);
    }
    return draw.count;
}
} // namespace frog
