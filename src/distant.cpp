#include "distant.hpp"
#include "regions.hpp"
#include "vector_wire.hpp"

namespace frog {
namespace {
using namespace vector_tile;
constexpr int half = side / 2;
constexpr int bound = side * 3 / 4; // Includes every rotation of the centred tile.
constexpr int zoom = 13;
constexpr int tiles = 1 << zoom;
constexpr double step = 360 * rad / tiles;

// The longest edges usually follow streets. Multiplying their angles by
// four lets the two sides of a block vote for the same grid orientation.
Vertex axes(std::span<const Vertex> ring) {
    double x = 0, y = 0;
    Vertex a = ring.back();
    for (auto b : ring) {
        double u = b.x - a.x, v = b.y - a.y;
        double c = u * u - v * v, s = 2 * u * v;
        double d = u * u + v * v;
        if (d > 0) {
            x += (c * c - s * s) / d;
            y += 2 * c * s / d;
        }
        a = b;
    }
    double angle = .25 * std::atan2(y, x);
    return {std::cos(angle), std::sin(angle)};
}

// A world-coordinate seed also breaks equal-area ties on a dense page.
// Ties by array index or longitude can discard entire neighbourhoods.
uint32_t location(const SkylineBlock& block, const DistantPage& page) {
    return architecture::blockSeed(page.key.x, page.key.y, block.shape, page.span);
}

// Generalized footprints have no facade or height tags. Only add height
// in occupied blocks. The same centres grade both levels of detail.
void style(SkylineBlock& block, const DistantPage& page, float density) {
    auto parcel = architecture::blockSite(page.origin, page.key.x, page.key.y, block.shape, page.span);
    uint32_t seed = parcel.seed;
    float central = parcel.site.urban;
    float floors = 2 + (seed & 1u) + std::round(density * (1 + ((seed >> 1) & 3u)));
    if (parcel.site.region == architecture::Paris)
        floors = 3 + std::round(2 * density) + (seed & 1u);
    else {
        float uplift = parcel.site.region == architecture::NewYork ? 3.7f : 1.55f;
        floors += std::round(central * density * uplift);
    }
    float bonus = 3 + ((seed >> 4) & 7u) + ((seed & 0x700) == 0 ? 8 : 0);
    floors += std::round(parcel.site.business * density * bonus);
    block.size.z = .46f + std::min(24.f, floors) * 3.12f;
    block.size.w = float(parcel.appearance(block.size).paint & 0xffffffu);
}

struct Band {
    int left, right, top;
};

struct Skyline {
    DistantPage page;
    double metres, vertical2, vertical3;
    int64_t verticesLeft = 800000, workLeft = 32000000;
    std::vector<uint8_t> excluded;
    struct Crossing {
        float x;
        int previous;
    };
    std::array<int, bound * 2> heads;
    std::vector<Crossing> edges;
    std::vector<float> row;
    std::vector<Band> active, next;

    explicit Skyline(TileKey key) {
        if (key.z != zoom || key.x < 0 || key.x >= tiles || key.y < 0 || key.y >= tiles)
            wire::invalid();
        double lat = std::atan(std::sinh((tiles * .5 - key.y - .5) * step));
        page.key = key;
        page.origin = {lat / rad, (key.x + .5) * 360. / tiles - 180., 0.};
        page.span = radius * step * std::cos(lat);
        metres = page.span / side;
        double s = std::sin(lat);
        vertical2 = .5 * step * s;
        vertical3 = step * step * (2 * s * s - 1.) / 6.;
        heads.fill(-1);
    }
    void charge(int64_t amount) {
        workLeft -= amount;
        if (workLeft < 0)
            throw std::runtime_error("Skyline page exceeds geometry work limit");
    }

    // Trace the centreline of a street even where the generalized building
    // layer joins blocks across it. Major roads get one extra texel.
    void line(const Attributes& a, std::span<const Vertex> path) {
        auto k = a.kind;
        bool road = a.layer == Layer::transportation;
        bool wide = road && (k == "motorway" || k == "trunk" || k == "primary" || k == "secondary");
        if (!wide && !(road && (k == "tertiary" || k == "minor" || k == "rail")) &&
            !(a.layer == Layer::waterway && (k == "river" || k == "canal")) &&
            !(a.layer == Layer::aeroway && (k == "runway" || k == "taxiway")))
            return;
        excluded.resize(side * side);
        for (size_t i = 1; i < path.size(); ++i) {
            Vertex p = path[i - 1], q = path[i];
            double dx = q.x - p.x, dy = q.y - p.y;
            int n = std::max(1, int(std::ceil(std::max(std::abs(dx), std::abs(dy)))));
            charge(4 * (n + 1));
            dx /= n;
            dy /= n;
            for (int j = 0; j <= n; ++j) {
                int x = int(std::floor(p.x + dx * j - wide * .5));
                int y = int(std::floor(p.y + dy * j - wide * .5));
                if (unsigned(x) >= unsigned(side - wide) || unsigned(y) >= unsigned(side - wide))
                    continue;
                auto dst = excluded.data() + y * side + x;
                dst[0] = 1;
                if (wide)
                    dst[1] = dst[side] = dst[side + 1] = 1;
            }
        }
    }

    void blocks(Band b, int bottom, Vertex axis) {
        int w = b.right - b.left, d = bottom - b.top;
        if (std::min(w, d) < 2 || w * d * metres * metres < 120)
            return;
        int nx = int(std::ceil(w * metres / 88)), ny = int(std::ceil(d * metres / 76));
        // Inset each side by 2% to leave visible gaps between nearby roofs.
        double width = w / double(nx), depth = d / double(ny);
        charge(nx * ny * 8);
        if (page.blocks.size() + nx * ny > distantLimit * 32)
            wire::invalid();
        for (int j = 0; j < ny; ++j) {
            for (int i = 0; i < nx; ++i) {
                double u = b.left + (i + .5) * width, v = b.top + (j + .5) * depth;
                double x = axis.x * u - axis.y * v, y = axis.y * u + axis.x * v;
                double t = y / side;
                float z = float(metres * y * (1. + t * (vertical2 + t * vertical3)));
                page.blocks.push_back({{float(metres * x), z, float(axis.x), float(axis.y)},
                                       {float(width * metres * .48), float(depth * metres * .48), 0, 0}});
            }
        }
    }

    // Carry compatible occupied intervals down from the previous scanline.
    // Their intersection fits every row, including rows cut by a courtyard.
    void band(int left, int right, int y, size_t& previous, Vertex axis) {
        if (right - left < 2)
            return;
        Band b{left, right, y};
        while (previous < active.size()) {
            Band p = active[previous];
            if (p.left >= right)
                break;
            int lo = std::max(p.left, left), hi = std::min(p.right, right);
            if ((hi - lo) * 3 >= 2 * std::max(p.right - p.left, right - left)) {
                b = {lo, hi, p.top};
                ++previous;
                break;
            }
            if (p.right > right)
                break;
            blocks(p, y, axis);
            ++previous;
        }
        next.push_back(b);
    }

    void strip(int left, int right, int y, size_t& previous, Vertex axis) {
        double x = half + (.5 + left) * axis.x - (.5 + y) * axis.y;
        double z = half + (.5 + left) * axis.y + (.5 + y) * axis.x;
        int start = left;
        for (int i = left; i < right; ++i, x += axis.x, z += axis.y) {
            int u = int(std::floor(x)), v = int(std::floor(z));
            if (unsigned(u) < side && unsigned(v) < side && (excluded.empty() || !excluded[v * side + u]))
                continue;
            band(start, i, y, previous, axis);
            start = i + 1;
        }
        band(start, right, y, previous, axis);
    }

    void polygon(const Attributes& attrs, const Polygon& poly) {
        bool built = attrs.layer == Layer::buildings;
        auto k = attrs.kind;
        if (!built) {
            if (attrs.layer != Layer::water && attrs.layer != Layer::cover &&
                !(attrs.layer == Layer::landuse &&
                  (k == "pitch" || k == "cemetery" || k == "park" || k == "recreation_ground" ||
                   k == "playground" || k == "railway")) &&
                !(attrs.layer == Layer::aeroway && (k == "apron" || k == "runway")))
                return;
            excluded.resize(side * side);
        }
        Vertex axis = built ? axes(poly.ring(0)) : Vertex{1., 0.};
        auto local = [axis](Vertex p) {
            double x = p.x - half, y = p.y - half;
            return Vertex{x * axis.x + y * axis.y, y * axis.x - x * axis.y};
        };
        int limit = built ? bound : half;
        auto pixel = [limit](double t) { return std::clamp(int(std::ceil(t - .5)), -limit, limit); };
        int first = limit, last = -limit;
        // The half-open edge rule counts a shared corner once. All rings
        // contribute to one crossing list per row, including holes.
        edges.clear();
        for (size_t i = 0; i < poly.ends.size(); ++i) {
            auto ring = poly.ring(i);
            Vertex p = local(ring.back());
            for (auto v : ring) {
                Vertex a = p;
                p = local(v);
                Vertex b = p;
                if (a.y > b.y)
                    std::swap(a, b);
                int lo = pixel(a.y), hi = pixel(b.y);
                if (lo == hi)
                    continue;
                charge(hi - lo);
                if (edges.size() + size_t(hi - lo) > 524288)
                    wire::invalid();
                first = std::min(first, lo);
                last = std::max(last, hi);
                double slope = (b.x - a.x) / (b.y - a.y);
                for (int y = lo; y < hi; ++y) {
                    int& head = heads[y + bound];
                    edges.push_back({float(a.x + (y + .5 - a.y) * slope), head});
                    head = int(edges.size() - 1);
                }
            }
        }
        for (int y = first; y < last; ++y) {
            row.clear();
            for (int i = heads[y + bound]; i != -1; i = edges[i].previous)
                row.push_back(edges[i].x);
            heads[y + bound] = -1;
            charge(row.size() * std::bit_width(row.size()));
            std::sort(row.begin(), row.end());
            size_t previous = 0;
            for (size_t j = 1; j < row.size(); j += 2) {
                int left = pixel(row[j - 1]), right = pixel(row[j]);
                charge(2 * (right - left));
                if (built)
                    strip(left, right, y, previous, axis);
                else
                    std::fill_n(excluded.data() + (half + y) * side + half + left, right - left, 1);
            }
            if (built) {
                while (previous < active.size())
                    blocks(active[previous++], y, axis);
                active.swap(next);
                next.clear();
            }
        }
        for (Band b : active)
            blocks(b, last, axis);
        active.clear();
    }

    void finish() {
        // Count area before pruning to preserve the difference between a
        // dense neighbourhood and an isolated building of the same size.
        if (page.blocks.empty())
            return;
        constexpr int cells = 16;
        auto cell = [&](const SkylineBlock& b) {
            int x = int((b.shape.x / page.span + .5) * cells);
            int z = int((b.shape.y / page.span + .5) * cells);
            return (std::clamp(z, 0, cells - 1) + 1) * (cells + 2) + std::clamp(x, 0, cells - 1) + 1;
        };
        std::array<float, (cells + 2) * (cells + 2)> area{}, density{};
        for (auto& b : page.blocks)
            area[cell(b)] += 4 * b.size.x * b.size.y;
        for (int z = 1; z <= cells; ++z) {
            for (int x = 1; x <= cells; ++x) {
                int i = z * (cells + 2) + x;
                double total = 0;
                for (int j = i - cells - 2; j <= i + cells + 2; j += cells + 2)
                    total += area[j - 1] + area[j] + area[j + 1];
                int count = (x == 1 || x == cells ? 2 : 3) * (z == 1 || z == cells ? 2 : 3);
                double cover = total * cells * cells / (count * page.span * page.span);
                density[i] = float(std::clamp((cover - .07) / .29, 0., 1.));
            }
        }
        if (page.blocks.size() > distantLimit) {
            auto mid = page.blocks.begin() + distantLimit;
            auto larger = [&](const SkylineBlock& a, const SkylineBlock& b) {
                float aa = a.size.x * a.size.y, ab = b.size.x * b.size.y;
                if (aa != ab)
                    return aa > ab;
                return location(a, page) < location(b, page);
            };
            std::nth_element(page.blocks.begin(), mid, page.blocks.end(), larger);
            std::vector<SkylineBlock>(page.blocks.begin(), mid).swap(page.blocks);
        }
        for (auto& block : page.blocks)
            style(block, page, density[cell(block)]);
    }
};
} // namespace

DistantPage decodeDistant(TileKey key, std::span<const uint8_t> pbf) {
    Skyline builder(key);
    vector_tile::wire::decode(builder, pbf);
    builder.finish();
    return std::move(builder.page);
}
} // namespace frog
