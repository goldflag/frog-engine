#include "airfields.hpp"
#include "airside.hpp"
#include "city_stream.hpp"
#include "picking.hpp"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <stdexcept>

namespace {
using namespace frog;
using namespace frog::airside;
using namespace frog::architecture;

void require(bool condition, std::string_view what) {
    if (!condition)
        throw std::runtime_error(std::string(what));
}

void coverage(const Airport& field, Vec3 gate, Vec3 neighbour) {
    auto at = field.location(gate);
    require(length(field.local(at) - gate) < 1.e-6, "airport chart round trip");
    require(nearby(at) == &field && airside::chart(at).w == float(field.reference.alt), "apron uniform");
    require(grade(at, 0., 72.) == field.reference.alt && grade(at, 11000., 72.) == 72. &&
                grade(field.location({111., 0., 2700.}), 0., 72.) == 72.,
            "apron and transition");
    require(field.replaces(at) && !field.replaces(field.location(neighbour)), "footprint bounds");
    // Named meshes and their grade must be present before the first
    // vector tile arrives. The same chart supports CPU height queries.
    CityStream pages({}, false, {}, 0, {}, false);
    auto camera = Camera{position(at.lat, at.lon, 180.), .1, -.18};
    auto frame = frameOf(camera, 1280, 720, 0., 14., 1, 0);
    CityMap map{};
    require(pages.map(frame, map) && frame.site.w == 4.f, "cold-cache airport chart");
    require(pages.ground(at, 80., .1) == field.reference.alt, "CPU ground datum");
    auto all = cityLandmarks();
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i].apron && nearby(all[i].at) == &field)
            require(map.landmarks[i].w > 0 && map.landmarks[i].y == float(field.reference.alt),
                    "airside placement before tile streaming");
    camera = Camera{position(31., 123., 130.), .1, -.18};
    frame = frameOf(camera, 1280, 720, 0., 14., 1, 0);
    map = {};
    require(!pages.map(frame, map), "unrelated regions still require pages");
    for (int zoom : {int(cityZoom), int(skylineZoom)}) {
        VectorTile tile;
        tile.key.z = zoom;
        tile.origin = field.reference;
        tile.span = 3100.;
        for (auto p : {gate, neighbour, gate}) {
            Building building{};
            auto offset = airside::chart(field.location(p));
            building.center = {offset.x, 24.f, offset.y, 34.f};
            tile.buildings.push_back(building);
            if (zoom == int(cityZoom))
                tile.identities.push_back(tile.buildings.size());
        }
        replaceLandmarks(tile);
        require(tile.buildings.size() == 1, "remove near and skyline proxies once");
        if (zoom == int(cityZoom))
            require(tile.identities.size() == 1 && tile.identities.front() == 2, "preserve feature ids");
        else
            require(tile.identities.empty(), "skyline has no id stream");
    }
}

struct Pad {
    Vec3 start, x, z;
    double width, depth;
    bool contains(Vec3 p) const {
        double u = dot(p - start, x), v = dot(p - start, z);
        return u >= -.001 && u <= width + .001 && v >= -.001 && v <= depth + .001;
    }
    bool separates(const Pad& p) const {
        auto center = [](const Pad& a) { return a.start + a.x * (a.width * .5) + a.z * (a.depth * .5); };
        auto half = [](const Pad& a, Vec3 axis) {
            return .5 * (a.width * std::abs(dot(a.x, axis)) + a.depth * std::abs(dot(a.z, axis)));
        };
        for (auto axis : {x, z, p.x, p.z})
            if (std::abs(dot(center(*this) - center(p), axis)) + .002 > half(*this, axis) + half(p, axis))
                return true;
        return false;
    }
};

void geometry(const Airport& field, const Airfields& runways) {
    auto table = runways.view(field.reference);
    std::vector<Pad> pads;
    size_t parked = 0, triangles = 0, lights = 0;
    double gap = 1.e8;
    for (const auto& site : airside::landmarks()) {
        if (nearby(site.at) != &field)
            continue;
        auto mesh = makeLandmark(site);
        auto& vertices = mesh.vertices;
        auto point = [&](size_t i) {
            auto& p = vertices.at(i);
            return Vec3{p.x, p.y, p.z};
        };
        auto offset = airside::chart(site.at);
        auto foot = Vec3{offset.x, 0, offset.y};
        triangles += mesh.indices.size() / 3;
        lights += mesh.lights.size();
        require(site.apron == field.reference.alt && !mesh.lights.empty(), site.name);
        for (unsigned i = 0; i < table.control[0]; ++i) {
            auto [t, s, mark] = table.strips[i];
            double alongLo = 1.e9, alongHi = -1.e9, acrossLo = 1.e9, acrossHi = -1.e9;
            for (auto& v : vertices) {
                double u = (foot.x + v.x) * mark.z / offset.z - t.x, w = foot.z + v.z - t.y;
                double along = u * t.z + w * t.w, across = u * t.w - w * t.z;
                alongLo = std::min(alongLo, along);
                alongHi = std::max(alongHi, along);
                acrossLo = std::min(acrossLo, across);
                acrossHi = std::max(acrossHi, across);
            }
            // The entire group must lie beyond one edge of the runway
            // rectangle. This tests triangle interiors as well as vertices.
            gap = std::min(gap, std::max({alongLo - s.x, -alongHi - s.x, acrossLo - s.y, -acrossHi - s.y}));
            require(gap > 88., "clear the runway grading and pavement");
        }
        std::optional<Pad> stand;
        bool occupied = false, found = false;
        for (size_t i = 0; i < vertices.size(); ++i) {
            auto& v = vertices[i];
            require(std::hypot(v.x, v.z) <= std::hypot(site.east, site.south) + 1., site.name);
            auto g = Geo{site.at.lat - v.z / (radius * rad),
                         site.at.lon + v.x / (radius * rad * std::cos(site.at.lat * rad)), 0.};
            require(std::abs(grade(g, 1., 22.) - site.apron) < .001, "no stands on blended terrain");
            if (v.material == standPaving && v.u == 0 && v.v == 0) {
                require(found == occupied, "aircraft and stand agree");
                auto a = point(i), x = point(i + 1) - a, z = point(i + 3) - a;
                stand = Pad{a + foot, unit(x), unit(z), length(x), length(z)};
                require(std::abs(stand->width - double((v.color >> 24) & 127)) < .001, "line is centred");
                for (auto& other : pads)
                    require(stand->separates(other), "non-overlapping hardstands");
                pads.push_back(*stand);
                occupied = v.color >> 31u;
                found = false;
                parked += occupied;
            }
            if (v.material == cabinWindows || v.material == aircraftPaint) {
                require(stand && stand->contains(point(i) + foot), "aircraft within assigned stand");
                found |= v.material == cabinWindows;
            }
        }
        require(found == occupied, "last stand");
        for (size_t i = 0; i < mesh.indices.size(); i += 3) {
            auto p = point(mesh.indices[i]);
            auto n = cross(point(mesh.indices[i + 1]) - p, point(mesh.indices[i + 2]) - p);
            for (int j = 0; j < 3; ++j) {
                auto& v = vertices[mesh.indices[i + j]];
                require(dot(n, {v.nx, v.ny, v.nz}) > .34 * length(n), "triangle winding and smooth normals");
            }
        }
        if (site.name.find("Control Tower") != std::string_view::npos) {
            auto axis = tangent(site.at).up;
            auto hit = pickLandmark(site, {}, axis * (radius + 400.), axis * (-1.), 0.f, site.apron);
            require(hit && std::abs(400. - hit->distance - site.at.alt - site.apron) < 1.1,
                    "tower picking datum");
        }
    }
    require(pads.size() >= 60 && parked >= 40 && parked < pads.size() && lights > 40,
            "active and vacant stands");
    require(triangles < 250000, "static triangle budget per field");
    std::printf("%zu stands, %zu parked, %zu triangles, %zu lamps", pads.size(), parked, triangles, lights);
    if (table.control[0])
        std::printf(", %.1f m to nearest runway", gap);
    std::puts("");
}
} // namespace

int main(int argc, char** argv) {
    try {
        auto path = std::filesystem::path(argc > 1 ? argv[1] : "data") / "runways.bin";
        Airfields fields;
        if (std::filesystem::is_regular_file(path))
            require(fields.load(path), "installed runway data");
        coverage(sfo, {-532., 20., 41.}, {-433., 0., -76.});
        coverage(haneda, {148., 0., -810.}, {286., 0., 949.});
        require(!nearby({37.79, -122.41, 0}) && airside::chart({0., 0., 0.}).w == 0.f, "inactive chart");
        geometry(sfo, fields);
        geometry(haneda, fields);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
