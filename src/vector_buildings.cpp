#include "vector_internal.hpp"
#include "park_survey.hpp"
#include "housing.hpp"
#include <array>
#include <charconv>
#include <numeric>

namespace frog::vector_tile {
namespace {
constexpr size_t maxLoop = shapes[farTree - 1];
constexpr double epsilon = 1e-11;
void clean(Ring& path) {
    size_t n = 0;
    for (auto p : path) {
        if (n && path[n - 1] == p)
            continue;
        while (n >= 2 && std::abs(cross(path[n - 2], path[n - 1], p)) < epsilon)
            --n;
        path[n++] = p;
    }
    while (n >= 3 && std::abs(cross(path[n - 2], path[n - 1], path[0])) < epsilon)
        --n;
    path.resize(n);
    if (n >= 3 && std::abs(cross(path.back(), path[0], path[1])) < epsilon)
        path.erase(path.begin());
}
double inside(Vertex p, int plane) {
    if (plane == 0)
        return p.x;
    if (plane == 1)
        return side - p.x;
    if (plane == 2)
        return p.y;
    return side - p.y;
}
void clip(Ring& path, int plane) {
    Ring clipped;
    auto a = path.back();
    double da = inside(a, plane);
    for (auto b : path) {
        double db = inside(b, plane);
        if ((da < 0) != (db < 0)) {
            double t = da / (da - db);
            clipped.push_back({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t});
        }
        if (db >= 0)
            clipped.push_back(b);
        a = b;
        da = db;
    }
    path.swap(clipped);
}

// Keep an outline whole whenever at least one neighbour sees both ends
// within its buffer. The tile on the deep side owns it. Clip to the
// shared edge only when the feature exceeds BOTH neighbours' buffers.
bool owned(Ring& shell, unsigned& planes) {
    constexpr double buffer = side / 64.;
    for (int edge = 0; edge < 4; edge++) {
        double lo = 1e10, hi = -lo;
        for (auto p : shell) {
            double d = inside(p, edge);
            lo = std::min(lo, d);
            hi = std::max(hi, d);
        }
        if (hi <= 0)
            return false;
        if (lo >= 0)
            continue;
        if (lo <= -buffer && hi >= buffer) {
            planes |= 1u << edge;
        } else {
            if (lo + hi < 0 || (lo + hi == 0 && (edge & 1)))
                return false;
        }
    }
    for (int edge = 0; edge < 4; edge++)
        if (planes & (1u << edge)) {
            clip(shell, edge);
            if (shell.size() < 3)
                return false;
        }
    clean(shell);
    return shell.size() >= 3;
}

// A courtyard cut by the tile boundary is open to that edge. Splice the
// inner wall directly into the shell where the two clipped edges overlap.
bool notch(Ring& shell, Ring& hole, unsigned planes, TileBuilder& builder) {
    for (int e = 0; e < 4; e++)
        if (planes & (1u << e)) {
            auto on = [&](Vertex p) { return std::abs(inside(p, e)) < epsilon; };
            auto along = [&](Vertex p) { return e < 2 ? p.y : p.x; };
            for (size_t j = 0; j < hole.size(); j++) {
                size_t next = (j + 1) % hole.size();
                Vertex a = hole[j], b = hole[next];
                if (!on(a) || !on(b))
                    continue;
                builder.charge(shell.size());
                for (size_t i = 0; i < shell.size(); i++) {
                    auto p = shell[i], q = shell[(i + 1) % shell.size()];
                    if (!on(p) || !on(q))
                        continue;
                    double length = along(q) - along(p);
                    if (!length)
                        continue;
                    double first = (along(b) - along(p)) / length, last = (along(a) - along(p)) / length;
                    if (first < 0 || last > 1 || first >= last)
                        continue;
                    std::rotate(hole.begin(), hole.begin() + next, hole.end());
                    shell.insert(shell.begin() + i + 1, hole.begin(), hole.end());
                    clean(shell);
                    return true;
                }
            }
        }
    return false;
}

// Quantization sometimes leaves an otherwise valid courtyard touching its
// outer wall (or another courtyard) at one corner. Use that contact as the
// join. A synthetic second connection would split the roof in two.
bool touching(Ring& shell, Ring& hole) {
    auto between = [](Vertex a, Vertex b, Vertex p) {
        return std::abs(cross(a, b, p)) < epsilon &&
               (p.x - a.x) * (p.x - b.x) + (p.y - a.y) * (p.y - b.y) < 0;
    };
    for (size_t i = 0, j = shell.size() - 1; i < shell.size(); j = i++) {
        Vertex a = shell[j], b = shell[i];
        for (size_t k = 0, m = hole.size() - 1; k < hole.size(); m = k++) {
            Vertex p = hole[m], q = hole[k];
            if (b != q && !between(a, b, q) && !between(p, q, b))
                continue;
            std::rotate(hole.begin(), hole.begin() + k, hole.end());
            if (b != q) {
                if (between(a, b, q))
                    hole.push_back(q);
                else
                    hole.insert(hole.begin(), b);
            }
            shell.insert(shell.begin() + i, hole.begin(), hole.end());
            return true;
        }
    }
    return false;
}

// Join each hole to the first wall hit by a westward ray. Processing holes
// from west to east lets the ray hit a previously joined courtyard as well.
// The two opposite edges of the bridge are hidden inside the building.
// This keeps both the original single-loop GPU format and the picker.
bool join(Ring& shell, const Ring& hole) {
    Vertex p = hole.front();
    double left = -1e10;
    size_t after = shell.size();
    for (size_t i = 0, j = shell.size() - 1; i < shell.size(); j = i++) {
        Vertex a = shell[j], b = shell[i];
        if ((a.y > p.y) == (b.y > p.y))
            continue;
        double x = a.x + (p.y - a.y) * (b.x - a.x) / (b.y - a.y);
        if (x <= p.x && x > left) {
            left = x;
            after = i;
        }
    }
    if (after == shell.size())
        return false;
    Ring result;
    result.reserve(shell.size() + hole.size() + 3);
    result.insert(result.end(), shell.begin(), shell.begin() + after);
    Vertex cut{left, p.y};
    if (cut != p && shell[(after + shell.size() - 1) % shell.size()] != cut)
        result.push_back(cut);
    result.insert(result.end(), hole.begin(), hole.end());
    if (cut != p)
        result.push_back(p);
    if (shell[after] != cut)
        result.push_back(cut);
    result.insert(result.end(), shell.begin() + after, shell.end());
    shell.swap(result);
    return true;
}
bool courtyards(Ring& shell, const Polygon& poly, unsigned planes, TileBuilder& builder) {
    std::vector<Ring> holes;
    for (size_t i = 1; i < poly.ends.size(); ++i) {
        auto path = poly.ring(i);
        Ring hole(path.begin(), path.end());
        for (int edge = 0; edge < 4 && hole.size() >= 3; edge++)
            if (planes & (1u << edge))
                clip(hole, edge);
        clean(hole);
        if (hole.size() < 3 || area(hole) >= 0)
            continue;
        if (planes && notch(shell, hole, planes, builder)) {
            if (shell.size() < 3 || shell.size() > maxLoop)
                return false;
            continue;
        }
        auto west = std::min_element(hole.begin(), hole.end(), [](Vertex a, Vertex b) { return a.x < b.x; });
        std::rotate(hole.begin(), west, hole.end());
        holes.push_back(std::move(hole));
    }
    std::sort(holes.begin(), holes.end(),
              [](const Ring& a, const Ring& b) { return a.front().x < b.front().x; });
    for (auto& hole : holes) {
        builder.charge(shell.size() * (hole.size() + 1));
        if (!touching(shell, hole) && !join(shell, hole))
            return false;
        if (shell.size() > maxLoop)
            return false;
    }
    return true;
}

// Clip ears in the original pixel plane. In a bridged courtyard the same
// vertex may have two indices, so endpoint tests compare coordinates.
bool triangulate(const Ring& path, TileBuilder& builder) {
    uint32_t n = uint32_t(path.size());
    auto& out = builder.out.triangles;
    auto emit = [&](uint32_t i, uint32_t j, uint32_t k) {
        out.push_back(i);
        out.push_back(j);
        out.push_back(k);
    };
    if (n == 3) {
        emit(0, 1, 2);
        return true;
    }
    uint32_t next[maxLoop], prev[maxLoop];
    for (uint32_t i = 0; i < n; i++) {
        next[i] = i + 1;
        prev[i] = i - 1;
    }
    next[n - 1] = 0;
    prev[0] = n - 1;
    uint32_t cur = 1, skips = 0, flat = n;
    while (n > 2) {
        auto a = path[prev[cur]], b = path[cur], c = path[next[cur]];
        double orientation = cross(a, b, c);
        bool ear = orientation > epsilon;
        if (orientation > epsilon && n > 3) {
            builder.charge(n);
            for (uint32_t k = next[next[cur]]; k != prev[cur]; k = next[k]) {
                Vertex p = path[k];
                if (p == a || p == b || p == c)
                    continue;
                if (cross(a, b, p) >= -epsilon && cross(b, c, p) >= -epsilon && cross(c, a, p) >= -epsilon) {
                    ear = false;
                    break;
                }
            }
        }
        if (!ear) {
            if (std::abs(orientation) <= epsilon)
                flat = cur;
            if (++skips < n) {
                cur = next[cur];
                continue;
            }
            // Clipping a concave outline can leave a zero-area seam. Keep
            // exactly n-2 GPU triangles without creating a high aspect-ratio
            // sliver when the seam is later projected to a curved chart.
            if (flat >= path.size())
                return false;
            cur = flat;
            emit(cur, cur, cur);
        } else
            emit(prev[cur], cur, next[cur]);
        next[prev[cur]] = next[cur];
        prev[next[cur]] = prev[cur];
        --n;
        skips = 0;
        flat = uint32_t(path.size());
        cur = next[cur];
    }
    return true;
}

uint64_t identity(TileKey key, const Ring& shell, float minimum) {
    // The provider groups unrelated footprints into a single feature with
    // a single id. Anchor each footprint in the world instead. Rotation of
    // the exterior's start vertex and tile-local draw order are immaterial.
    auto point = [&](Vertex p) {
        uint64_t x = uint64_t(std::llround((key.x * side + p.x) * 16.)) & 0x7ffffff;
        uint64_t y = uint64_t(std::llround((key.y * side + p.y) * 16.));
        return (x << 32) | uint32_t(y);
    };
    size_t first = 0;
    for (size_t i = 1; i < shell.size(); i++)
        if (point(shell[i]) < point(shell[first]))
            first = i;
    uint64_t hash = 14695981039346656037ull ^ uint64_t(std::round(100. * minimum));
    for (size_t i = 0; i < shell.size(); i++) {
        hash ^= point(shell[(first + i) % shell.size()]);
        hash *= 1099511628211ull;
    }
    return hash ? hash : 1;
}
uint32_t wallColor(std::string_view value, uint32_t fallback) {
    if (value.size() == 7 && value[0] == '#') {
        uint32_t hex = 0;
        const char* end = value.data() + value.size();
        auto result = std::from_chars(value.data() + 1, end, hex, 16);
        if (result.ec == std::errc{} && result.ptr == end)
            return hex;
    }
    if (value == "white")
        return 0xeeeae6;
    if (value == "grey" || value == "gray")
        return 0xaaaaa9;
    if (value == "beige")
        return 0xdcc7a7;
    if (value == "brown")
        return 0x946e54;
    if (value == "red")
        return 0xad624c;
    return fallback;
}

// The two halves of a large block usually have different areas, centroids
// and feature ids. Give them the same facade and fallback height by sampling
// the common cut. Quantization absorbs sub-texel clipping differences.
Vertex seamAnchor(const Ring& shell, unsigned planes) {
    int edge = 0;
    while (!(planes & (1u << edge)))
        ++edge;
    double low = side, high = 0;
    for (auto p : shell)
        if (std::abs(inside(p, edge)) < epsilon) {
            double t = edge < 2 ? p.y : p.x;
            low = std::min(low, t);
            high = std::max(high, t);
        }
    double mid = .5 * (low + high);
    double cut = (edge & 1) ? side : 0;
    return edge < 2 ? Vertex{cut, mid} : Vertex{mid, cut};
}
uint32_t seamSeed(TileKey key, Vertex p) {
    unsigned x = unsigned(std::llround((side * key.x + p.x) * .5)) & 0x3fffff;
    unsigned y = unsigned(std::llround((side * key.y + p.y) * .5));
    return recipe((uint64_t(x) << 32) | y);
}

// Only infer missing heights. A little variation in floor count and in
// inter-storey height avoids a row of unrelated buildings with one eave.
float estimateHeight(architecture::Location site, float area, uint32_t seed) {
    using namespace architecture;
    float u = float(seed & 255) / 255.f;
    float v = float((seed >> 19) & 255) / 255.f;
    float floors = area < 60 ? 1 : area < 205 ? 2 : area < 1780 ? 3.f + std::round(1.45f * u) : 2;
    if (area > 80) {
        float town = site.region == Paris ? 4.9f : site.region == Italy ? 4.1f : 3.2f;
        if (site.region == NewYork && area > 160)
            town = 4.6f;
        float urban = town + 1.9f * u + site.business * (area > 215 ? 3.f + 3.5f * v : .7f);
        floors = std::round(floors + site.urban * (urban - floors));
    }
    return floors * (3.04f + .38f * v) + .48f;
}

constexpr uint32_t profileLimit = architecture::maxRoofEdges;
float orientation(Point a, Point b, Point c) {
    return (b.x - a.x) * (c.z - a.z) - (b.z - a.z) * (c.x - a.x);
}
// Preserve the original ear triangulation. A positive-area strip along
// every edge and an orientation-preserving cap leave no folds. Thin court
// wings and very short returns can reduce the run, or keep the flat roof.
bool insetCap(const Point* edge, uint32_t* roof, uint32_t n, Point* cap, float run,
              const architecture::Neighbours* links, bool split = false) {
    if (n < 3 || n > profileLimit)
        return false;
    for (uint32_t i = 0; i < n; ++i)
        cap[i] = architecture::inset(edge[links[i].previous], edge[i], edge[links[i].next], run);
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t j = (i + 1) % n;
        if (links[i].next != j)
            continue;
        if (orientation(edge[i], edge[j], cap[i]) <= .001f || orientation(cap[i], edge[j], cap[j]) <= .001f)
            return false;
        // A second pitch introduces an intermediate ring. A convex strip
        // at each edge stays convex when both offsets are interpolated.
        if (split &&
            (orientation(edge[i], edge[j], cap[j]) <= .001f || orientation(edge[i], cap[j], cap[i]) <= .001f))
            return false;
    }
    const uint32_t length = 3 * (n - 2);
    uint32_t alt[3 * (profileLimit - 2)];
    unsigned changes = 0;
    for (uint32_t i = 0; i < length; i += 3) {
        auto index = changes ? alt : roof;
        auto a = index[i], b = index[i + 1], c = index[i + 2];
        if (a == b || b == c || a == c)
            return false;
        if (orientation(cap[a], cap[b], cap[c]) > .005f)
            continue;
        // An acute ear can invert after offsetting a concave outline.
        // Try the opposite diagonal of its adjacent quadrilateral, only
        // when *both* triangulations remain valid on *both* surfaces.
        if (changes >= 6)
            return false;
        if (!changes)
            std::copy_n(roof, length, alt);
        bool repaired = false;
        for (unsigned side = 0; side < 3 && !repaired; ++side) {
            auto p = alt[i + side], u = alt[i + (side + 1) % 3], v = alt[i + (side + 2) % 3];
            for (unsigned j = 0; j < length; ++j) {
                unsigned t = j - j % 3;
                if (alt[j] != v || alt[t + (j + 1) % 3] != u)
                    continue;
                auto q = alt[t + (j + 2) % 3];
                if (orientation(edge[p], edge[u], edge[q]) <= .005f ||
                    orientation(edge[p], edge[q], edge[v]) <= .005f ||
                    orientation(cap[p], cap[u], cap[q]) <= .005f ||
                    orientation(cap[p], cap[q], cap[v]) <= .005f)
                    continue;
                alt[i] = p;
                alt[i + 1] = u;
                alt[i + 2] = q;
                alt[t] = p;
                alt[t + 1] = q;
                alt[t + 2] = v;
                ++changes;
                repaired = true;
                break;
            }
        }
        if (!repaired)
            return false;
    }
    if (changes)
        std::copy_n(alt, length, roof);
    return true;
}
architecture::Roofline profile(architecture::Material m, uint32_t seed, float h, float halfWidth,
                               const Point* edge, uint32_t* roof, uint32_t n, Point* cap) {
    using namespace architecture;
    if (n > profileLimit || h < 5.8f || halfWidth < 1.6f || (m.paint & 0x0a000000u))
        return {};
    Region city = Region(m.code & 15u);
    Roof cover = Roof((m.code >> 7) & 7u);
    bool paris = m.paint & 0x10000000u;
    bool classic = paris || (m.paint & 0x20000000u);
    bool hip = cover == Clay || cover == Ceramic || cover == Slate;
    bool glass = m.paint & 0x04000000u;
    uint32_t roll = recipe(uint64_t(seed) << 16);
    unsigned chance = roll % 100;
    float v = float((roll >> 12) & 255) / 255.f;
    Roofline section;
    Neighbours links[profileLimit];
    bool initialized = false;
    auto prepare = [&] {
        if (!initialized)
            for (uint32_t i = 0; i < n; ++i)
                links[i] = neighbours(edge, n, i, m.paint & joinedWall);
        initialized = true;
    };
    if (classic && h > 11.f && halfWidth > 3.1f && chance < (paris ? 79u : 21u)) {
        prepare();
        // A shallow metal upper pitch above a steep dormer storey. Try
        // the full roof first, then a shorter run on narrow court wings.
        float run = std::min(halfWidth * .88f, 5.45f + 2.12f * v);
        float rise = std::min(h * .231f, 3.18f + .85f * v);
        for (int i = 0; i < 3 && run >= 2.45f; ++i, run *= .71f) {
            Roofline attic{Mansard, run, rise};
            attic = Roofline::unpack(attic.packed());
            if (insetCap(edge, roof, n, cap, attic.run, links, true))
                return attic;
        }
    }
    if (classic && chance < (paris ? 96u : 67u)) {
        if (paris || (roll & 0x80000000u))
            section = {Sloping, .85f + 1.23f * v, std::min(paris ? 2.9f : 2.35f, h * .24f)};
        else
            section = {Sloping, std::min(halfWidth * .92f, 5.73f), std::min(2.65f, h * .22f)};
    } else if (hip && chance < 89) {
        float run = std::min(halfWidth * .915f, 5.47f + 1.63f * v);
        section = {Sloping, run, std::min(run * .49f, h * .24f)};
    } else if (h > 17 && halfWidth > 4.5f) {
        // Set one or more storeys back from the cornice, staying inside
        // the mapped height even on an Art Deco or a glass tower.
        unsigned rate = city == NewYork ? 59 : city == Japan ? 49 : glass ? 37 : 21;
        if (chance < rate) {
            float step = glass ? 3.86f : 3.53f;
            float floors = std::clamp(std::floor(h * (.024f + .04f * v)), 1.f, 4.f);
            section = {Setback, std::min(halfWidth * .35f, 1.85f + 2.15f * v), step * floors};
        }
    }
    if (section.profile == Flat)
        return {};
    prepare();
    section = Roofline::unpack(section.packed());
    for (int i = 0; i < 5 && section.run >= (classic ? .25f : .5f); ++i) {
        if (insetCap(edge, roof, n, cap, section.run, links))
            return section;
        float reduce = hip && !classic && i < 2 ? .75f : .5f;
        section.run = std::floor(section.run * 8.f * reduce) * .125f;
        if (hip && !classic)
            section.rise = std::max(.75f, std::round(section.rise * 4.f * reduce) * .25f);
    }
    return {};
}
} // namespace

void TileBuilder::building(const Attributes& attrs, const Polygon& poly, bool measured) {
    if (poly.vertices.size() > maxLoop)
        return;
    auto ring = poly.ring(0);
    Ring shell(ring.begin(), ring.end());
    unsigned planes = 0;
    // Survey pages already assign each entire stack a single owner.
    if (measured)
        clean(shell);
    else if (!owned(shell, planes))
        return;
    if (shell.size() < 3)
        return;
    auto id = identity(out.key, shell, attrs.minimum);
    double longest = 0;
    Vertex u{};
    for (size_t i = 0; i < shell.size(); ++i) {
        auto a = shell[i], b = shell[(i + 1) % shell.size()];
        double dx = b.x - a.x, dy = b.y - a.y;
        double length = dx * dx + dy * dy;
        if (length > longest) {
            u = {dx, dy};
            longest = length;
        }
    }
    if (longest < epsilon)
        return;
    if (poly.ends.size() > 1 && !courtyards(shell, poly, planes, *this))
        return;
    double m = metresPerPixel();
    double footprint = area(shell) * m * m;
    if (footprint < 1. || shell.size() > maxLoop)
        return;
    uint32_t start = uint32_t(out.points.size()), roof = uint32_t(out.triangles.size());
    Point axis{float(u.x / std::sqrt(longest)), float(u.y / std::sqrt(longest))};
    float x0 = 1e6f, z0 = 1e6f, x1 = -x0, z1 = -z0;
    for (auto q : shell) {
        Point p = local(q);
        out.points.push_back(p);
        float x = p.x * axis.x + p.z * axis.z, z = p.z * axis.x - p.x * axis.z;
        x0 = std::min(x0, x);
        x1 = std::max(x1, x);
        z0 = std::min(z0, z);
        z1 = std::max(z1, z);
    }
    float w = (x1 - x0) * .5f, d = (z1 - z0) * .5f;
    float x = (x0 + x1) * .5f, z = (z0 + z1) * .5f;
    Point center{x * axis.x - z * axis.z, x * axis.z + z * axis.x};
    uint32_t seed = recipe(id);
    Point anchor = center;
    if (planes) {
        auto cut = seamAnchor(shell, planes);
        anchor = local(cut);
        seed = seamSeed(out.key, cut);
    }
    Geo at = out.origin;
    at.lat -= anchor.z / (radius * rad);
    at.lon += anchor.x / out.span * (360. / (1 << 14));
    auto site = architecture::locate(at);
    bool compact = shell.size() == 4 && d < 10 && footprint > 3.6f * w * d;
    // Compact cottages often have a porch return or a recessed stair.
    // Preserve those measured corners and split the cap at the ridge.
    bool alpine = site.region == architecture::Alpine;
    bool cottage = alpine || site.region == architecture::Britain || site.region == architecture::Japan ||
                   site.region == architecture::Nordic || site.region == architecture::Continental ||
                   site.region == architecture::NorthAmerica || site.region == architecture::Italy ||
                   site.region == architecture::Mediterranean;
    bool irregular = cottage && poly.ends.size() == 1 && shell.size() > 4 && shell.size() <= 28 &&
                     d < (alpine ? 13.f : 10.f) && footprint > (alpine ? 2.21f : 2.79f) * w * d;
    bool pitched = !measured && !planes && !attrs.minimum && (compact || irregular);
    float size = planes ? 1200.f : float(footprint);
    // The default 5 m groups include low park pavilions. Midtown office
    // estimates can raise them above the canopy. Honour the map fallback
    // here while retaining explicit heights and the nearby avenue fronts.
    bool pavilion = attrs.estimate && !attrs.minimum && attrs.height == 5 &&
                    site.region == architecture::NewYork && ParkSurvey::contains(at);
    float height = attrs.estimate && !pavilion ? attrs.minimum + estimateHeight(site, size, seed) : attrs.height;
    auto material = architecture::material(site, seed, size, height, pitched);
    if (pitched)
        architecture::fitHouse(at, site, seed, unsigned(shell.size()), size, attrs.estimate, material, height,
                               axis, w, d);
    // The floor estimate ends at the eaves. Allow for the attic of a
    // chalet without shrinking a two-storey guess into a bungalow. An
    // explicit height already includes the roof.
    if (attrs.estimate && alpine && (material.paint & (1u << 27)))
        height += std::min(2.64f, .35f * d);
    material.paint = (material.paint & 0xff000000u) | wallColor(attrs.color, material.paint & 0xffffffu);
    // On a river, the same five-metre source group can include moored
    // structures and pontoons. Don't grow apartment blocks on the water.
    Vertex mid{side * (.5 + center.x / out.span), side * (.5 + center.z / out.span)};
    bool afloat = attrs.estimate && attrs.height == 5 && waterAt(mid) >= 192 &&
                  std::all_of(shell.begin(), shell.end(), [&](Vertex p) {
                      return waterAt({.7 * p.x + .3 * mid.x, .7 * p.y + .3 * mid.y}) >= 160;
                  });
    if (afloat) {
        height = attrs.height;
        material.code = 0;
        material.paint = (material.paint & 0xffffffu) | (1u << 25);
    }
    if (w < .15f || d < .15f || height <= attrs.minimum || height > 1200 || !triangulate(shell, *this)) {
        out.points.resize(start);
        out.triangles.resize(roof);
        return;
    }
    float base = attrs.minimum > 0 ? attrs.minimum : -2.2f;
    // A chalet is seated at the survey height under its centre. Carry
    // the footing down the slope to close the downhill wall. Raised
    // parts must keep the explicit clearance supplied by the map.
    if (measured && !attrs.minimum)
        base = -std::clamp(.23f * std::hypot(w, d), 2.6f, 12.f);
    if (site.region == architecture::Alpine && !afloat && !attrs.minimum)
        base = -std::clamp(.62f * std::hypot(w, d), 2.2f, 14.f);
    float dy = (height - base) * .5f;
    uint32_t bin = 1, n = uint32_t(shell.size());
    const Point* loop = out.points.data() + start;
    uint32_t* indices = out.triangles.data() + roof;
    Point cap[profileLimit];
    architecture::Roofline section{};
    if (!measured && !afloat && !attrs.minimum && !planes) {
        if (n <= profileLimit) {
            // Include the extra contour passes in the decoder work budget.
            charge(n * 11);
            if (poly.ends.size() > 1) {
                charge(n * n);
                material.paint |= architecture::joinedWall;
            }
        }
        section = profile(material, seed, height, std::min(w, d), loop, indices, n, cap);
    }
    // Existing indirect bins hold 9*N-6 vertices. Each extra strip adds
    // six per edge. No duplicated footprints or changes to storage limits.
    bool gable = material.paint & (1u << 27);
    unsigned vertices = architecture::roofVertices(n, section, gable);
    while (!(gable && n == 4) && shapes[bin] * 9 - 6 < vertices)
        ++bin;
    Float4 kit{};
    bool stack = (material.paint & 0x30000000u) || ((material.code >> 7) & 7u) == architecture::Clay;
    if (!measured && !afloat && !gable && !attrs.minimum && height > 4 && (height > 13 || seed % 4 != 0) && w > 2 &&
        d > 2) {
        // Chimney shafts go through the pitched roof to the floor below.
        // Lift houses and plant must stand on a flat, supported cap.
        bool shaft = stack && section.profile != architecture::Setback;
        kit = equipment(section.strips() && !shaft ? cap : loop, indices, n, center);
        // Extra groups use the original footprint ears. Only a shaft
        // can occupy a pitch outside the inset supporting a flat cap.
        if (!planes && kit.z > 1.7f && n >= 4 && n <= profileLimit && height > 8 &&
            (shaft || section.profile == architecture::Flat) && footprint >= 485.) {
            unsigned count = vertices + 6 + architecture::plantGroups(n) * architecture::plantVertices;
            unsigned candidate = bin;
            while (candidate + 1 < farTree && shapes[candidate] * 9 < count)
                ++candidate;
            // Use spare vertices first. Only move up a bin when the
            // additional cost is proportionate to the size of the roof.
            unsigned budget = footprint >= 1580 ? 288 : footprint >= 720 ? 144 : 0;
            if (shapes[candidate] * 9 >= count && (shapes[candidate] - shapes[bin]) * 9 <= budget) {
                bin = candidate;
                material.paint |= architecture::satellitePlant;
            }
        }
    }
    if (gable && (material.code >> 18u) && (site.region != architecture::Japan || n == 4)) {
        // Record actual clearance, even for a concave house. The shared
        // rooftop draw has room for its overhangs and flue or ridge cap.
        kit = equipment(loop, indices, n, center);
        kit.z = std::min(kit.z, 4.5f);
    }
    kit.w = float(material.code | section.packed());
    float allowance = 1 + kit.z * .28f;
    if (kit.z > 1.7f && (stack || gable))
        allowance = std::max(allowance, 2.5f);
    if (kit.z > 5 && site.region == architecture::NewYork)
        allowance = std::max(allowance, 5.6f);
    float radiusB = std::sqrt(w * w + d * d + dy * dy) + allowance;
    out.buildings.push_back({{center.x, height, center.z, radiusB},
                             {axis.x, axis.z, w, d},
                             start,
                             n,
                             roof,
                             bin,
                             seed,
                             material.paint,
                             base,
                             0.f,
                             kit});
    out.identities.push_back(id);
    confidence.push_back(
        uint8_t((poly.ends.size() > 1 ? 4 : 0) + (!attrs.estimate ? 2 : 0) + (!attrs.color.empty() ? 1 : 0)));
    if (out.buildings.size() > maxVectorBuildings * 2 || out.points.size() > maxVectorPoints * 2 ||
        out.triangles.size() > maxVectorIndices * 2)
        trimBuildings();
}

void TileBuilder::trimBuildings() {
    // Identical exteriors at the same base can appear multiple times in
    // one source tile. Prefer a courtyard and measured attributes. Stacked
    // parts have distinct minimum heights, so they retain independent keys.
    std::vector<uint32_t> order(out.buildings.size());
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&](uint32_t i, uint32_t j) {
        if (out.identities[i] != out.identities[j])
            return out.identities[i] < out.identities[j];
        if (confidence[i] != confidence[j])
            return confidence[i] > confidence[j];
        return out.buildings[i].center.y > out.buildings[j].center.y;
    });
    order.erase(std::unique(order.begin(), order.end(),
                            [&](uint32_t i, uint32_t j) { return out.identities[i] == out.identities[j]; }),
                order.end());
    if (order.size() == out.buildings.size() && order.size() <= maxVectorBuildings &&
        out.points.size() <= maxVectorPoints && out.triangles.size() <= maxVectorIndices)
        return;
    // The most crowded tiles keep the largest silhouettes independently of
    // PBF feature order. This never culls a road, water mask or contact print.
    auto rank = [&](uint32_t i) {
        // Survey stacks fit before map insertion. Keep all their supports
        // together even if a newer map fills the remaining bins.
        if (confidence[i] == 8)
            return 1.e12f;
        auto& b = out.buildings[i];
        return b.center.y * (b.axes.z + b.axes.w) + b.axes.z * b.axes.w;
    };
    std::sort(order.begin(), order.end(), [&](uint32_t i, uint32_t j) {
        float a = rank(i), b = rank(j);
        return a == b ? out.identities[i] < out.identities[j] : a > b;
    });
    VectorTile kept;
    std::vector<uint8_t> keptConfidence;
    size_t count = std::min<size_t>(order.size(), maxVectorBuildings);
    kept.buildings.reserve(count);
    kept.identities.reserve(count);
    keptConfidence.reserve(count);
    kept.points.reserve(std::min<size_t>(maxVectorPoints, out.points.size()));
    kept.triangles.reserve(std::min<size_t>(maxVectorIndices, out.triangles.size()));
    for (auto i : order) {
        if (kept.buildings.size() >= maxVectorBuildings)
            break;
        auto b = out.buildings[i];
        uint32_t length = (b.count - 2) * 3;
        if (kept.points.size() + b.count > maxVectorPoints ||
            kept.triangles.size() + length > maxVectorIndices)
            continue;
        auto p = out.points.begin() + b.first;
        auto t = out.triangles.begin() + b.roof;
        b.first = uint32_t(kept.points.size());
        b.roof = uint32_t(kept.triangles.size());
        kept.buildings.push_back(b);
        kept.identities.push_back(out.identities[i]);
        keptConfidence.push_back(confidence[i]);
        kept.points.insert(kept.points.end(), p, p + b.count);
        kept.triangles.insert(kept.triangles.end(), t, t + length);
    }
    out.buildings.swap(kept.buildings);
    out.identities.swap(kept.identities);
    out.points.swap(kept.points);
    out.triangles.swap(kept.triangles);
    confidence.swap(keptConfidence);
}

// Two long shared walls usually bound a single London plot. Continue
// their ridges across the street-facing row. Use only exact common edges
// on the same decoded tile. Neighbouring wings of a large outline, roofs
// spanning courtyards and ambiguous four-way joins stay independent.
void TileBuilder::terraces() {
    using namespace architecture;
    if (locate(out.origin).region != Britain || out.buildings.empty())
        return;
    struct Edge {
        std::array<float, 4> endpoints;
        unsigned index;
        bool turn;
    };
    struct Lot {
        unsigned parent;
        int turn = -1;
        unsigned floors{}, count{}, depth{};
        unsigned sample = ~0u;
    };
    std::vector<Edge> edges;
    std::vector<Lot> lots;
    lots.reserve(out.buildings.size());
    for (unsigned i = 0; i < out.buildings.size(); ++i) {
        lots.push_back({i});
        auto& b = out.buildings[i];
        if (regionOf(b) != Britain || !gabled(b) || !HouseRoof::unpack(uint32_t(b.equipment.w)).rise ||
            b.count > 12 || std::max(b.axes.z, b.axes.w) > 9.6f || std::min(b.axes.z, b.axes.w) > 5.1f)
            continue;
        auto p = out.points.data() + b.first;
        Point a = p[b.count - 1];
        for (unsigned j = 0; j < b.count; ++j) {
            Point c = p[j];
            float u = c.x - a.x, v = c.z - a.z;
            float length = std::hypot(u, v);
            if (length > 5.1f && length > 1.34f * std::max(b.axes.z, b.axes.w)) {
                float agreement = std::abs(u * b.axes.x + v * b.axes.y) / length;
                if (agreement < .18f || agreement > .98f) {
                    std::array<float, 4> key{a.x, a.z, c.x, c.z};
                    if (a.x > c.x || (a.x == c.x && a.z > c.z))
                        key = {c.x, c.z, a.x, a.z};
                    edges.push_back({key, i, agreement > .98f});
                }
            }
            a = c;
        }
    }
    auto root = [&](unsigned k) {
        while (k != lots[k].parent) {
            lots[k].parent = lots[lots[k].parent].parent;
            k = lots[k].parent;
        }
        return k;
    };
    std::sort(edges.begin(), edges.end(),
              [](const Edge& l, const Edge& r) { return l.endpoints < r.endpoints; });
    for (size_t k = 0; k < edges.size();) {
        size_t first = k++;
        while (k < edges.size() && edges[first].endpoints == edges[k].endpoints)
            ++k;
        if (k - first != 2)
            continue;
        auto& l = edges[first];
        auto& r = edges[first + 1];
        auto aligned = [&](Edge e) { return lots[e.index].turn < 0 || lots[e.index].turn == int(e.turn); };
        if (!aligned(l) || !aligned(r) || l.index == r.index)
            continue;
        auto a = root(l.index), b = root(r.index);
        if (out.identities[b] < out.identities[a])
            std::swap(a, b);
        lots[b].parent = a;
        lots[l.index].turn = l.turn;
        lots[r.index].turn = r.turn;
    }
    for (unsigned i = 0; i < lots.size(); ++i) {
        if (lots[i].turn < 0)
            continue;
        auto& b = out.buildings[i];
        if (lots[i].turn) {
            b.axes = {-b.axes.y, b.axes.x, b.axes.w, b.axes.z};
        }
        auto& row = lots[root(i)];
        row.depth += unsigned(std::round(8.f * b.axes.w));
        row.floors += unsigned(std::round((b.center.y - roofRise(b)) / 3.1f));
        // Elect an unpainted address without depending on decode order.
        if (!(confidence[i] & 1u) && (row.sample == ~0u || out.identities[i] < out.identities[row.sample]))
            row.sample = i;
        ++row.count;
    }
    for (unsigned i = 0; i < lots.size(); ++i) {
        if (lots[i].turn < 0)
            continue;
        auto& b = out.buildings[i];
        auto group = root(i);
        auto row = lots[group];
        float floors = std::clamp(std::round(float(row.floors) / row.count), 1.f, 4.f);
        float rise = std::min(3.48f, .605f * float(row.depth) / float(8 * row.count));
        if (confidence[i] & 2u)
            rise = std::min(rise, .29f * b.center.y);
        auto crest = HouseRoof{rise, 0}.packed();
        auto cover = roofOf(out.buildings[group]);
        auto code = (uint32_t(b.equipment.w) & 127u) | (unsigned(cover) << 7) | crest;
        // Lots on the same terrace usually share masonry. Preserve
        // explicit paint and occasional individually renovated fronts.
        if (!(confidence[i] & 1u) && i != row.sample && b.seed % 9u != 0u) {
            const auto& source = out.buildings[row.sample];
            code = (code & ~112u) | (uint32_t(wallOf(source)) << 4);
            b.paint = (b.paint & 0xff000000u) | (source.paint & 0xffffffu);
        }
        b.equipment.w = float(code);
        if (!(confidence[i] & 2u)) {
            float pitch = 3.03f + .24f * float(out.buildings[group].seed & 31u) / 31.f;
            b.center.y = .42f + floors * pitch + roofRise(b);
            b.center.w = std::hypot(std::hypot(b.axes.z, b.axes.w), .5f * (b.center.y - b.base)) + 2.7f;
        }
    }
}
} // namespace frog::vector_tile
