#include "picking.hpp"
#include <algorithm>
#include <limits>

namespace frog {
namespace {
// Express a straight ECEF ray and the geometry in one tangent frame. This
// accounts for Earth's curvature over the entire Bay and keeps vertex
// coordinates close enough to the origin for millimetre-scale float spacing.
const auto basis = tangent({bayLat, bayLon, 0});
const auto origin = basis.up * radius;
Vec3 local(Vec3 p) {
    auto g = fromBayChart(p);
    return basis.local(position(g.lat, g.lon, g.alt) - origin);
}
Float4 bound(Vec3 center, double r) {
    return {float(center.x), float(center.y), float(center.z), float(r * 1.005 + .02)};
}
Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
struct Probe {
    Vec3 origin, direction;
    ObjectHit best{std::numeric_limits<double>::infinity(), 0, {}};

    bool overlaps(Float4 s) const {
        Vec3 c = Vec3{s.x, s.y, s.z} - origin;
        auto delta = c - direction * std::clamp(dot(c, direction), 0., best.distance);
        return dot(delta, delta) <= s.w * s.w;
    }
    // Two-sided triangles also work through the open underside of a deck.
    void triangle(Vec3 a, Vec3 b, Vec3 c, uint64_t id, std::string_view name) {
        Vec3 u = b - a, v = c - a, p = cross(direction, v);
        double det = dot(u, p);
        if (std::abs(det) < 1.e-10)
            return;
        Vec3 offset = origin - a;
        double x = dot(offset, p) / det;
        if (x < 0. || x > 1.)
            return;
        Vec3 q = cross(offset, u);
        double y = dot(direction, q) / det;
        if (y < 0. || x + y > 1.)
            return;
        double distance = dot(v, q) / det;
        if (distance > .05 && distance < best.distance)
            best = {distance, id, name};
    }
};
} // namespace

void CityPicker::addLandmarks(std::span<const Landmark> parts) {
    size_t nv = 0, ni = 0;
    for (auto& mesh : parts) {
        nv += mesh.vertices.size();
        ni += mesh.indices.size();
    }
    vertices.reserve(vertices.size() + nv);
    indices.reserve(indices.size() + ni);
    for (auto& mesh : parts) {
        if (mesh.indices.empty())
            continue;
        uint32_t first = uint32_t(indices.size()), base = uint32_t(vertices.size());
        Vec3 low{1e10, 1e10, 1e10}, high{-1e10, -1e10, -1e10};
        for (auto v : mesh.vertices) {
            auto p = local({v.x, v.y, v.z});
            low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
            high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
            vertices.push_back({float(p.x), float(p.y), float(p.z)});
        }
        for (auto i : mesh.indices)
            indices.push_back(base + i);
        structures.push_back({bound((low + high) * .5, .5 * length(high - low)), first,
                              uint32_t(mesh.indices.size()), mesh.name});
    }
}
void CityPicker::takeBuildings(District&& data) {
    buildings = std::move(data.buildings);
    identities = std::move(data.identities);
    points = std::move(data.points);
    roofs = std::move(data.triangles);
    auto region = data.table.region[1];
    for (uint32_t i = 0; i < region.buildings; i++) {
        auto g = data.groups[region.first + i];
        auto s = g.sphere;
        blocks.push_back({bound(local({s.x, s.y, s.z}), s.w), g.first, g.count, "Building"});
    }
}
std::optional<ObjectHit> CityPicker::intersect(Vec3 eye, Vec3 direction) const {
    auto at = bayChart(geographic(eye));
    if (at.y > 36000. || std::max(std::abs(at.x), std::abs(at.z)) > 42000.)
        return {};
    Probe ray{basis.local(eye - origin), basis.local(direction)};
    for (auto& group : structures) {
        if (!ray.overlaps(group.bound))
            continue;
        for (uint32_t j = group.first; j < group.first + group.count; j += 3)
            ray.triangle(vertices[indices[j]], vertices[indices[j + 1]], vertices[indices[j + 2]], 0,
                         group.name);
    }
    // Reuse the same 256 m groups as the GPU. Only a candidate volume
    // needs its footprint lifted to the actual eaves and foundation.
    std::vector<Vec3> top, bottom;
    for (auto& group : blocks) {
        if (!ray.overlaps(group.bound))
            continue;
        for (uint32_t i = group.first; i < group.first + group.count; i++) {
            const auto& b = buildings[i];
            auto p = b.center;
            if (!ray.overlaps(bound(local({p.x, .5 * (p.y + b.base), p.z}), p.w)))
                continue;
            auto id = identities[i];
            bool gabled = b.count == 4 && (b.paint & 0x08000000u) && b.axes.w < 10;
            float rise = gabled ? std::min(3.f, b.axes.w * .42f) : 0.f;
            top.resize(b.count);
            bottom.resize(b.count);
            auto loop = points.data() + b.first;
            for (uint32_t j = 0; j < b.count; j++) {
                auto [x, z] = loop[j];
                top[j] = local({x, p.y - rise, z});
                bottom[j] = local({x, b.base, z});
            }
            auto emit = [&](Vec3 a, Vec3 b, Vec3 c) { ray.triangle(a, b, c, id, group.name); };
            for (uint32_t j = 0; j < b.count; j++) {
                uint32_t k = (j + 1) % b.count;
                emit(bottom[j], top[j], bottom[k]);
                emit(bottom[k], top[j], top[k]);
            }
            if (gabled) {
                auto edge = [&](int j) {
                    return std::hypot(loop[j].x - loop[j + 1].x, loop[j].z - loop[j + 1].z);
                };
                int turn = edge(0) < edge(1);
                auto ridge = [&](int j, int k) {
                    auto a = loop[(turn + j) % 4], d = loop[(turn + k) % 4];
                    return local({(a.x + d.x) * .5, p.y, (a.z + d.z) * .5});
                };
                auto a = top[turn], b = top[turn + 1], c = top[turn + 2], d = top[(turn + 3) % 4];
                auto e = ridge(0, 3), f = ridge(1, 2);
                emit(a, e, b);
                emit(b, e, f);
                emit(c, f, d);
                emit(d, f, e);
                emit(a, d, e);
                emit(b, f, c);
            } else {
                for (uint32_t j = b.roof; j < b.roof + 3 * (b.count - 2); j += 3)
                    emit(top[roofs[j]], top[roofs[j + 1]], top[roofs[j + 2]]);
            }
        }
    }
    if (!std::isfinite(ray.best.distance))
        return {};
    return ray.best;
}
} // namespace frog
