#include "picking.hpp"
#include "regions.hpp"
#include "vector_tile.hpp"
#include "city_landmarks.hpp"
#include "observation_wheel.hpp"
#include "rivers.hpp"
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
template <class Transform>
void volume(Probe& ray, const Building& b, std::span<const Point> points, std::span<const uint32_t> roofs,
            uint64_t id, std::string_view name, Transform local, std::vector<Vec3>& top,
            std::vector<Vec3>& bottom) {
    auto p = b.center;
    bool gabled = architecture::gabled(b);
    auto section = architecture::Roofline::unpack(uint32_t(b.equipment.w));
    float rise = architecture::roofRise(b);
    top.resize(b.count);
    bottom.resize(b.count);
    auto loop = points.data() + b.first;
    for (uint32_t j = 0; j < b.count; j++) {
        auto [x, z] = loop[j];
        top[j] = local({x, p.y - rise, z});
        bottom[j] = local({x, b.base, z});
    }
    auto emit = [&](Vec3 a, Vec3 b, Vec3 c) { ray.triangle(a, b, c, id, name); };
    for (uint32_t j = 0; j < b.count; j++) {
        uint32_t k = (j + 1) % b.count;
        emit(bottom[j], top[j], bottom[k]);
        emit(bottom[k], top[j], top[k]);
    }
    if (gabled && b.count > 4) {
        // Clip each original ear at the longitudinal ridge, matching
        // irregularGable in city.vert. The pitched surface is planar on
        // each side, including above concave returns in the footprint.
        auto side = [&](Point q) { return (q.z - p.z) * b.axes.x - (q.x - p.x) * b.axes.y; };
        auto roof = [&](Point q) {
            float height = rise * std::min(1.f, std::abs(side(q)) / b.axes.w);
            return local({q.x, p.y - height, q.z});
        };
        auto ridge = [&](Point a, Point c) {
            float t = side(a) / (side(a) - side(c));
            return local({std::lerp(a.x, c.x, t), p.y, std::lerp(a.z, c.z, t)});
        };
        for (uint32_t j = 0; j < b.count; ++j) {
            uint32_t k = (j + 1) % b.count;
            Point a = loop[j], c = loop[k];
            bool crosses = (side(a) < 0) != (side(c) < 0);
            auto pivot = crosses ? ridge(a, c) : roof(c);
            emit(top[j], roof(a), pivot);
            emit(top[j], pivot, top[k]);
            emit(top[k], pivot, roof(c));
        }
        for (uint32_t j = b.roof; j < b.roof + 3 * (b.count - 2); j += 3) {
            Point a = loop[roofs[j]], c = loop[roofs[j + 1]], d = loop[roofs[j + 2]];
            bool sa = side(a) < 0, sc = side(c) < 0, sd = side(d) < 0;
            if (sa == sc && sc == sd) {
                emit(roof(a), roof(c), roof(d));
                continue;
            }
            if (sa == sc)
                std::swap(a, d);
            else if (sa == sd)
                std::swap(a, c);
            auto u = ridge(a, c), v = ridge(a, d);
            emit(roof(a), u, v);
            emit(u, roof(c), v);
            emit(v, roof(c), roof(d));
        }
    } else if (gabled) {
        auto edge = [&](int j) { return std::hypot(loop[j].x - loop[j + 1].x, loop[j].z - loop[j + 1].z); };
        auto roof = architecture::HouseRoof::unpack(uint32_t(b.equipment.w));
        auto projection = [&](int j) {
            return std::abs((loop[j + 1].x - loop[j].x) * b.axes.x + (loop[j + 1].z - loop[j].z) * b.axes.y);
        };
        int turn = roof.rise > 0 ? projection(0) < projection(1) : edge(0) < edge(1);
        auto mid = [&](int j, int k) {
            auto a = loop[(turn + j) % 4], d = loop[(turn + k) % 4];
            return Point{(a.x + d.x) * .5f, (a.z + d.z) * .5f};
        };
        auto ridge = [&](Point l, Point r) {
            return local({std::lerp(l.x, r.x, roof.hip), p.y, std::lerp(l.z, r.z, roof.hip)});
        };
        auto a = top[turn], b = top[turn + 1], c = top[turn + 2], d = top[(turn + 3) % 4];
        auto left = mid(0, 3), right = mid(1, 2);
        auto e = ridge(left, right), f = ridge(right, left);
        emit(a, e, b);
        emit(b, e, f);
        emit(c, f, d);
        emit(d, f, e);
        emit(a, d, e);
        emit(b, f, c);
    } else {
        if (section.profile != architecture::Flat && b.count <= architecture::maxRoofEdges) {
            Point cap[architecture::maxRoofEdges];
            bool cut[architecture::maxRoofEdges];
            for (uint32_t j = 0; j < b.count; ++j) {
                auto links = architecture::neighbours(loop, b.count, j, b.paint & architecture::joinedWall);
                cap[j] = architecture::inset(loop[links.previous], loop[j], loop[links.next], section.run);
                cut[j] = links.next != (j + 1) % b.count;
            }
            auto strip = [&](float y, float fraction = 1.f) {
                for (uint32_t j = 0; j < b.count; ++j) {
                    Point a = loop[j], c = cap[j];
                    bottom[j] = local({std::lerp(a.x, c.x, fraction), y, std::lerp(a.z, c.z, fraction)});
                }
                for (uint32_t j = 0; j < b.count; ++j) {
                    if (cut[j])
                        continue;
                    uint32_t k = (j + 1) % b.count;
                    emit(top[j], bottom[j], top[k]);
                    emit(top[k], bottom[j], bottom[k]);
                }
                top.swap(bottom);
            };
            if (section.profile == architecture::Setback)
                strip(p.y - rise);
            if (section.profile == architecture::Mansard)
                strip(p.y - rise * (1.f - architecture::Roofline::lowerPitch), section.knee());
            strip(p.y);
        }
        for (uint32_t j = b.roof; j < b.roof + 3 * (b.count - 2); j += 3)
            emit(top[roofs[j]], top[roofs[j + 1]], top[roofs[j + 2]]);
    }
}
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
            volume(ray, b, points, roofs, id, group.name, local, top, bottom);
        }
    }
    if (!std::isfinite(ray.best.distance))
        return {};
    return ray.best;
}
std::optional<ObjectHit> pickLandmark(const Sight& p,Terrain terrain,Vec3 eye,Vec3 dir,float worldSeconds,
                                      std::optional<double> level){
    auto frame=tangent(p.at);
    auto sea=frame.up*radius;
    Probe ray{frame.local(eye-sea),frame.local(dir)};
    double dist=std::hypot(ray.origin.x,ray.origin.z);
    if(dist>9600.)return {};
    double base=level ? *level : p.crossing ? riverDatum(p.at).x : terrain.surface(p.at,dist);
    if(!ray.overlaps(bound({0,base+p.at.alt*.5,0},std::hypot(p.at.alt*.5,std::hypot(p.east,p.south))+15.)))return {};
    auto model=makeLandmark(p);
    std::vector<Vec3> points;
    points.reserve(model.vertices.size());
    observation::Rotation rotation(worldSeconds);
    for (const auto& vertex : model.vertices) {
        auto v = rotation.point(vertex);
        auto elevated=position(p.at.lat-v.z/(radius*rad),p.at.lon+v.x/(radius*rad*std::cos(p.at.lat*rad)),v.y+base);
        points.push_back(frame.local(elevated-sea));
    }
    for(size_t i=0;i<model.indices.size();i+=3)
        ray.triangle(points[model.indices[i]],points[model.indices[i+1]],points[model.indices[i+2]],0,p.name);
    if(!std::isfinite(ray.best.distance))return {};
    return ray.best;
}
std::optional<ObjectHit> pickVectorTile(const VectorTile& tile, Terrain terrain, Vec3 eye, Vec3 dir) {
    const auto axes = tangent(tile.origin);
    const auto sea = axes.up * radius;
    Probe ray{axes.local(eye - sea), axes.local(dir)};
    if (std::hypot(ray.origin.x, ray.origin.z) > 24000. || std::abs(ray.origin.y) > 30000.)
        return {};
    const double r = radius * rad;
    const double parallel = r * std::cos(tile.origin.lat * rad);
    auto location = [&](double x, double z) {
        return Geo{tile.origin.lat - z / r, std::remainder(tile.origin.lon + x / parallel, 360.), 0.};
    };
    auto lift = [&](Vec3 p) {
        auto g = location(p.x, p.z);
        return axes.local(position(g.lat, g.lon, p.y) - sea);
    };
    // Cheap ray-to-footprint rejection before an elevation query. The extra
    // margin accounts for projection curvature at high latitudes.
    double flat = ray.direction.x * ray.direction.x + ray.direction.z * ray.direction.z;
    auto near = [&](double x, double z, double pad) {
        double dx = x - ray.origin.x, dz = z - ray.origin.z;
        double t = std::clamp((dx * ray.direction.x + dz * ray.direction.z) / std::max(1.e-14, flat), 0.,
                              ray.best.distance);
        dx -= t * ray.direction.x;
        dz -= t * ray.direction.z;
        return dx * dx + dz * dz <= pad * pad;
    };
    if (!near(0, 0, tile.span))
        return {};
    std::vector<Vec3> top, bottom;
    for (size_t i = 0; i < tile.buildings.size(); i++) {
        const auto p = tile.buildings[i].center;
        if (!near(p.x, p.z, p.w + 3.))
            continue;
        auto b = tile.buildings[i];
        Point anchor = b.equipment.z < 0.f ? Point{b.equipment.x, b.equipment.y} : Point{p.x, p.z};
        auto at = location(anchor.x, anchor.z);
        float h = float(terrain.surface(at, std::hypot(anchor.x - ray.origin.x, anchor.z - ray.origin.z)));
        b.center.y += h;
        b.base += h;
        if (!ray.overlaps(bound(lift({p.x, .5 * (b.center.y + b.base), p.z}), p.w + 1.)))
            continue;
        volume(ray, b, tile.points, tile.triangles, tile.identities[i], "Building", lift, top, bottom);
    }
    if (!std::isfinite(ray.best.distance))
        return {};
    return ray.best;
}
} // namespace frog
