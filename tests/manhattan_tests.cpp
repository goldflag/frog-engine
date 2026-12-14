#include "city_stream.hpp"
#include "picking.hpp"
#include "world_flight.hpp"
#include <algorithm>
#include <cstdio>
#include <stdexcept>

namespace {
using namespace frog;
void require(bool condition, std::string_view site, std::string_view reason) {
    if (!condition)
        throw std::runtime_error(std::string(site) + ": " + std::string(reason));
}
const Sight& landmark(std::string_view name) {
    auto list = manhattanLandmarks();
    auto p = std::find_if(list.begin(), list.end(), [&](const auto& s) { return s.name == name; });
    require(p != list.end(), name, "not registered");
    return *p;
}

size_t geometry(const Sight& site) {
    auto mesh = makeLandmark(site);
    double lo = 1.e5, hi = -1.e5;
    require(mesh.indices.size() % 3 == 0 && !mesh.indices.empty(), site.name, "triangle count");
    for (auto v : mesh.vertices) {
        require(std::isfinite(v.x + v.y + v.z + v.u + v.v), site.name, "finite vertex");
        require(std::abs(length({v.nx, v.ny, v.nz}) - 1.) < .001, site.name, "normal length");
        require(v.material <= architecture::litOffice, site.name, "material");
        require((v.color & 0x80000000u) == 0 || v.material == architecture::facade, site.name,
                "panel paint tag");
        hi = std::max(hi, double(v.y));
        lo = std::min(lo, double(v.y));
    }
    require(std::abs(hi - site.at.alt) < 2.5 && lo < 0., site.name, "ground and height");
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
        auto v = [&](size_t j) -> const auto& { return mesh.vertices.at(mesh.indices[i + j]); };
        auto point = [&](size_t j) { return Vec3{v(j).x, v(j).y, v(j).z}; };
        Vec3 n = architecture::cross(point(1) - point(0), point(2) - point(0));
        double area = length(n);
        require(area > 1.e-7, site.name, "degenerate geometry");
        for (int j = 0; j < 3; ++j)
            require(dot(n, {v(j).nx, v(j).ny, v(j).nz}) > .44 * area, site.name,
                    "winding and vertex normals");
    }
    return mesh.indices.size() / 3;
}

double height(std::string_view name, double x = 0., double z = 0.) {
    auto& site = landmark(name);
    auto frame = tangent(site.at);
    auto sea = frame.up * radius;
    double theta = site.angle * rad;
    Vec3 offset{x * std::cos(theta) - z * std::sin(theta), 700., x * std::sin(theta) + z * std::cos(theta)};
    auto hit = pickLandmark(site, {}, sea + frame.world(offset), frame.up * (-1.));
    if (hit)
        require(hit->name == name, name, "named picking");
    return hit ? 700. - hit->distance : 0.;
}
void profile() {
    constexpr auto trade = "One World Trade Center";
    require(height(trade) > 540., trade, "central mast");
    require(height(trade, 0., 28.) > 416., trade, "rotated roof");
    double corner = height(trade, 25., 25.);
    require(corner > 178. && corner < 254., trade, "sloping corner");
    constexpr auto p = "200 Vesey Street";
    require(height(p) > 225. && height(p, 14., 14.) < 214., p, "pyramid");
    constexpr auto q = "225 Liberty Street";
    require(height(q) > 197. && height(q, 15., 0.) > 192., q, "dome");
    constexpr auto y = "2 World Trade Center site";
    require(height(y) < 13., y, "future tower absent");
    constexpr auto liberty = "Statue of Liberty";
    require(height(liberty, -4.78, 2.47) > 91., liberty, "raised torch");
    double crown = height(liberty, .45, .68);
    require(crown > 82. && crown < 84., liberty, "central crown ray");
    for (int i = 0; i < 11; ++i) {
        double a = 2. * architecture::pi * i / 11.;
        auto p = architecture::ring(a - .5 * architecture::pi, 47.);
        auto q = architecture::ring(a - (.5 - 1. / 11.) * architecture::pi, 47.);
        require(height(liberty, p.x, p.z) > 8. && !height(liberty, q.x, q.z), liberty, "Fort Wood outline");
    }
    constexpr auto park = "270 Park Avenue";
    require(height(park) > 422. && height(park, 26.) > 329. && height(park, 45.) < 131., park, "terraces");
    constexpr auto vanderbilt = "One Vanderbilt";
    require(height(vanderbilt, -1., .61) > 426. && height(vanderbilt, -17., 22.) < 325., vanderbilt,
            "summit");
    constexpr auto east = "30 Hudson Yards";
    require(height(east, 56., 15.) > 334. && height(east, 56., -12.) == 0., east, "observation deck");
    constexpr auto steinway = "111 West 57th Street";
    require(height(steinway, 0., -12.) > 434. && height(steinway, 0., 9.9) < 201., steinway, "setbacks");
}

// Fly the actual scripted route, including the interpolated bends. Leave
// room for the base elevation wherever a tower reaches into the flight path.
void flightClearance() {
    for (int i = 0; i <= 920; ++i) {
        auto p = geographic(worldFlight(firstCityView, i * .1).camera.eye);
        for (auto& site : manhattanLandmarks()) {
            if (site.at.alt + 27. < p.alt)
                continue;
            double a = site.angle * rad;
            double u = radius * rad * (p.lon - site.at.lon) * std::cos(site.at.lat * rad);
            double v = radius * rad * (site.at.lat - p.lat);
            double x = u * std::cos(a) + v * std::sin(a), z = v * std::cos(a) - u * std::sin(a);
            if (std::abs(x) < site.east + 8. && std::abs(z) < site.south + 8.)
                require(height(site.name, x, z) + 22. < p.alt, site.name, "camera clearance");
        }
    }
}
// Decoded centres of all five 417 m One WTC fragments from the starter
// tile plus the mast. Stray parts used to produce a second full-height tower.
void parcels() {
    VectorTile tile;
    tile.origin = {40.710, -74.009, 0.};
    tile.span = 1850.;
    auto add = [&](double lat, double lon, float h) {
        Building b{};
        b.center = {float((lon - tile.origin.lon) * rad * radius * std::cos(tile.origin.lat * rad)), h,
                    float((tile.origin.lat - lat) * radius * rad), 0.};
        tile.buildings.push_back(b);
        tile.identities.push_back(tile.buildings.size());
    };
    add(40.7130017, -74.0131891, 417);
    add(40.7127041, -74.0130649, 417);
    add(40.7129086, -74.0135817, 417);
    add(40.7137800, -74.0129520, 152);
    add(40.7130958, -74.0127991, 417);
    add(40.7132977, -74.0133130, 417);
    add(40.7130025, -74.0131850, 541);
    add(40.7121818, -74.0111338, 374);
    replaceLandmarks(tile);
    require(tile.buildings.size() == 1 && tile.buildings.front().center.y == 152 &&
                tile.identities == std::vector<uint64_t>{4},
            "Lower Manhattan", "replace parts, preserve neighbour");
}
} // namespace

int main() {
    try {
        static_assert(sizeof(CityMap) < 16384);
        size_t triangles = 0;
        require(cityLandmarks().size() <= maxSights, "CityMap", "landmark capacity");
        for (const auto& site : manhattanLandmarks())
            triangles += geometry(site);
        require(triangles < 260000, "New York", "geometry budget");
        profile();
        flightClearance();
        parcels();
        std::printf("%zu Manhattan landmarks, %zu triangles\n", manhattanLandmarks().size(), triangles);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
