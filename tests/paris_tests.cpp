#include "paris.hpp"
#include "city_stream.hpp"
#include "picking.hpp"
#include "world_flight.hpp"
#include "ferries.hpp"
#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <string>

namespace {
using namespace frog;
void require(bool value, std::string_view name, const char* detail) {
    if (!value)
        throw std::runtime_error(std::string(name) + ": " + detail);
}

size_t geometry(const Sight& s, size_t& bytes) {
    auto m = makeLandmark(s);
    auto n = makeLandmark(s);
    bytes += m.vertices.size() * sizeof(m.vertices.front()) + m.indices.size() * sizeof(m.indices.front());
    size_t handVertices = 0;
    double highest = -999., lowest = 999.;
    double x = 0., z = 0., c = std::cos(s.angle * rad), sn = std::sin(s.angle * rad);
    require(!m.indices.empty() && m.indices.size() % 3 == 0, s.name, "triangles");
    require(m.indices == n.indices && m.vertices.size() == n.vertices.size(), s.name, "stable topology");
    for (size_t i = 0; i < m.vertices.size(); i++) {
        auto v = m.vertices[i], o = n.vertices[i];
        if (v.material == architecture::clockHand)
            ++handVertices;
        x = std::max(x, std::abs(v.x * c + v.z * sn));
        z = std::max(z, std::abs(v.z * c - v.x * sn));
        highest = std::max(highest, double(v.y));
        lowest = std::min(lowest, double(v.y));
        require(v.x == o.x && v.y == o.y && v.z == o.z && v.nx == o.nx && v.ny == o.ny && v.nz == o.nz &&
                    v.u == o.u && v.v == o.v && v.color == o.color && v.material == o.material,
                s.name, "determinism");
        require(std::isfinite(v.x + v.y + v.z + v.u + v.v), s.name, "finite vertex");
        require(std::abs(length({v.nx, v.ny, v.nz}) - 1.) < .001, s.name, "unit normal");
        require(v.color < 0x1000000 &&
                    (v.material <= architecture::beacon || v.material == architecture::office ||
                     v.material == architecture::litOffice || v.material == architecture::clockHand ||
                     v.material == architecture::ashlar),
                s.name, "material");
    }
    for (size_t i = 0; i < m.indices.size(); i += 3) {
        auto v = [&](size_t j) { return m.vertices.at(m.indices[i + j]); };
        auto p = [&](size_t j) {
            auto a = v(j);
            return Vec3{a.x, a.y, a.z};
        };
        auto f = architecture::cross(p(1) - p(0), p(2) - p(0));
        require(length(f) > .000001, s.name, "empty triangle");
        for (int j = 0; j < 3; j++) {
            auto a = v(j);
            require(dot(f, {a.nx, a.ny, a.nz}) > .36 * length(f), s.name, "outward winding");
        }
    }
    std::printf("%-28s %.1f x %.1f height %.1f (%.1f) %zu triangles\n", s.name.data(), x, z, highest, lowest,
                m.indices.size() / 3);
    if (s.name == "Louvre - Cour Carree" || s.name == "Musee d'Orsay")
        require(handVertices == 32, s.name, "two dials with minute and hour hands");
    require(m.indices.size() / 3 < 50000 && x < 251. && z < 123., s.name, "bounds and budget");
    require(std::abs(highest - s.at.alt) < .23 && lowest < 0., s.name, "height");
    return m.indices.size() / 3;
}
const Sight& site(std::string_view name) {
    for (auto& s : parisLandmarks())
        if (s.name == name)
            return s;
    throw std::runtime_error("Missing " + std::string(name));
}

Vec3 rotate(double angle, Vec3 v) {
    double a = angle * rad;
    return {v.x * std::cos(a) - v.z * std::sin(a), v.y, v.x * std::sin(a) + v.z * std::cos(a)};
}

// Exercise the interactive picker with the same tilted earth frame used
// for orbit targets. Open gates should let a horizontal ray pass through.
std::optional<ObjectHit> probe(const Sight& site, Vec3 local, Vec3 dir) {
    auto axes = tangent(site.at);
    double base = site.crossing ? riverDatum(site.at).x : 0.;
    Vec3 eye = axes.up * (radius + base) + axes.world(rotate(site.angle, local));
    auto hit = pickLandmark(site, {}, eye, axes.world(rotate(site.angle, dir)));
    require(!hit || hit->name == site.name, site.name, "picker name");
    return hit;
}

double roof(std::string_view name, double x = 0., double z = 0.) {
    auto hit = probe(site(name), {x, 300., z}, {0., -1., 0.});
    return hit ? 300. - hit->distance : 0.;
}

void profiles() {
    constexpr auto sully = "Louvre - Cour Carree";
    require(roof(sully, -72., 0.) > 42., sully, "clock pavilion");
    require(roof(sully, .0, .0) < 1. && roof(sully, 0., 70.) > 19.8, sully, "open courtyard");
    require(!probe(site(sully), {-95., 2., 0.}, {1., 0., 0.}), sully, "east-west passage");
    require(probe(site(sully), {92., 9., 4.07}, {-1., 0., 0.}).has_value(), sully,
            "solid stone over lower piers");
    constexpr auto arch = "Arc de Triomphe du Carrousel";
    require(!probe(site(arch), {-12., 2., 0.}, {1., 0., 0.}) &&
                probe(site(arch), {-12., 2., 4.1}, {1., 0., 0.}),
            arch, "arch and pier");
    constexpr auto rich = "Louvre - Richelieu Wing", denon = "Louvre - Denon Wing";
    require(roof(rich, -14., 19.) > 30. && roof(rich, -53., -14.) > 18., rich, "pavilion and glass roof");
    require(roof(denon, -14., -24.) > 30. && roof(denon, 25., 8.) < 7., denon,
            "pavilion and Visconti canopy");
    constexpr auto orsay = "Musee d'Orsay";
    require(roof(orsay, 14., 6.72) > 30. && roof(orsay, 14., -31.) < 26., orsay, "train shed");
    for (double x : {-46.49, 74.49})
        require(roof(orsay, x, -30.4) > 33., orsay, "clock pavilion");
    constexpr auto bridge = "Pont des Arts";
    require(site(bridge).crossing && std::abs(roof(bridge, 1., 0.) - 7.75) < .12, bridge, "walking surface");
    for (double sign : {-1., 1.}) {
        require(!probe(site(bridge), {-8., 1., 22. * sign}, {1., 0., 0.}), bridge,
                "open navigation channels");
        require(probe(site(bridge), {-8., 1., 11. * sign}, {1., 0., 0.}).has_value(), bridge, "stone piers");
        auto crown = probe(site(bridge), {0., 1., 22. * sign}, {0., 1., 0.});
        require(crown && crown->distance > 5.51 && crown->distance < 5.94, bridge, "arch rise");
    }
    constexpr auto institut = "Institut de France";
    require(roof(institut) > 43. && roof(institut, 54.86, -29.03) > 20., institut, "cupola and wings");
    constexpr auto dome = "Les Invalides - Dome", court = "Hotel des Invalides";
    require(roof(dome) > 106. && roof(dome, 0., -70.) > 33., dome, "cross and nave");
    require(!roof(court) && roof(court, 38., 7.) > 21., court, "Cour d'honneur");
    auto entry = probe(site(court), {0., 1.83, -85.}, {0., 0., 1.});
    require(entry && entry->distance > 132., court, "open north entrance");
    constexpr auto antin = "Palais de la Decouverte";
    require(roof(antin) > 28. && roof(antin, 0., 45.) < 24., antin, "rotunda over the side galleries");
    constexpr auto hall = "Grand Palais";
    require(roof(hall) > 60. && roof(hall, 5., 0.) > 42. && roof(hall, 0., 64.) > 35. &&
                roof(hall, 32., 66.) < 23.,
            hall, "dome, vault and aisles");
    constexpr auto petit = "Petit Palais";
    require(roof(petit, -27.73, 0.) > 37. && !roof(petit, .0, 13.), petit, "dome and garden");
    constexpr auto obelisk = "Place de la Concorde";
    require(roof(obelisk) > 30. && roof(obelisk, 0., -63.6) > 9. && roof(obelisk, 0., 64.) > 6., obelisk,
            "obelisk and basins");
    constexpr auto bourbon = "Palais Bourbon";
    require(roof(bourbon, 0., -6.) > 28. && roof(bourbon, -16., -7.) < 25., bourbon, "pediment");
    for (auto name : {"Hotel de Crillon", "Hotel de la Marine"})
        require(roof(name, 35.7, 31.4) > 20. && roof(name, 0., 30.8) > 18., name, "matching loggias");
}

// The starter uses water for the ornamental basins. Keep all other
// channels, unrelated trees and the separate river samples unchanged.
void courtyards() {
    VectorTile tile;
    tile.origin = {48.861012, 2.335854, 0.};
    constexpr int side = vectorGroundSide;
    tile.span = side * 2.;
    tile.ground.assign(4 * side * side, 177);
    auto sample = [&](int x, int z, int channel) {
        return tile.ground.at(4 * ((side / 2 + z / 2) * side + side / 2 + x / 2) + channel);
    };
    auto requirePaved = [&](int x, int z) {
        require(sample(x, z, 0) == 177 && !sample(x, z, 1) && !sample(x, z, 2) && sample(x, z, 3) == 177,
                "Court fitting", "water mask and preservation");
    };
    tile.trees = {{{-127.f, -48.f}, 1}, {{-168.f, -48.f}, 2}, {{-75.f, 22.f}, 3}};
    replaceLandmarks(tile);
    requirePaved(0, 0);
    requirePaved(41, 0);
    requirePaved(197, 73);
    require(sample(103, 39, 1) == 177 && sample(10, 119, 1) == 177 && sample(12, -58, 1) == 177, "Louvre",
            "confined to courts");
    require(tile.trees.size() == 2 && tile.trees.front().traits == 2, "Carrousel", "hedge centre clear");
    tile.origin = site("Place de la Concorde").at;
    std::fill(tile.ground.begin(), tile.ground.end(), 177);
    fitParisCourts(tile);
    requirePaved(28, -58);
    requirePaved(-28, 58);
    require(sample(0, 0, 1) == 177 && sample(-30, 74, 1) == 177, "Concorde", "two separate basins");
    auto fit = tile.ground;
    fitParisCourts(tile);
    require(tile.ground == fit, "Court fitting", "idempotent");
    tile.origin = {51.5, -.1, 0.};
    fitParisCourts(tile);
    require(tile.ground == fit, "Court fitting", "unrelated city");
    tile.origin = {48.8659928, 2.3215065 + 510. / (radius * rad * std::cos(48.8659928 * rad)), 0.};
    fitParisCourts(tile);
    requirePaved(-510, 0);
    tile.ground.clear();
    fitParisCourts(tile);
}

void parcelReplacement() {
    VectorTile tile;
    tile.origin = {48.862, 2.325, 0.};
    tile.span = 2600.;
    auto add = [&](double lat, double lon, float height) {
        Building b{};
        b.center = {float((lon - tile.origin.lon) * rad * radius * std::cos(tile.origin.lat * rad)), height,
                    float((tile.origin.lat - lat) * rad * radius), 0.};
        tile.buildings.push_back(b);
        tile.identities.push_back(tile.buildings.size());
    };
    // Starter locations of the obelisk and duplicate parts of its base.
    add(48.86547654, 2.32113122, 23.);
    add(48.86547721, 2.32113206, 1.);
    add(48.86546547, 2.3211203, 19.);
    add(48.86547018, 2.32114871, 19.);
    add(48.86548325, 2.32111296, 19.);
    add(48.86548824, 2.32113953, 19.);
    add(48.8645, 2.323, 24.);
    add(48.8550272, 2.3125410, 72.);
    add(48.8661716, 2.3125302, 50.);
    add(48.8662120, 2.3108701, 11.);
    add(48.8599188, 2.3265946, 19.);
    add(48.8599188, 2.3265946, 36.);
    replaceLandmarks(tile);
    require(tile.buildings.size() == 2 && tile.identities == std::vector<uint64_t>{7, 11}, "Paris",
            "parcel and identity filtering");
    auto bridge = site("Pont des Arts");
    tile.origin = bridge.at;
    tile.bridges = {{{0., 2.}, {0., 11.}, 11., 7., 1, 4}, {{160., 2.}, {160., 11.}, 13., 7., 1, 4}};
    replaceLandmarks(tile);
    require(tile.bridges.size() == 1 && tile.bridges.front().begin.x == 160.f, bridge.name,
            "bridge replacement");
}

// Ten samples per second along the interpolated Paris flight. Reserve
// 51 m for the local terrain (all these sites are below 46 m MSL).
void flightClearance() {
    for (int i = 0; i <= 930; i++) {
        auto p = geographic(worldFlight(12, i * .1).camera.eye);
        for (auto& s : parisLandmarks()) {
            const auto v = rotate(-s.angle, {(p.lon - s.at.lon) * rad * radius * std::cos(s.at.lat * rad), 0.,
                                             (s.at.lat - p.lat) * rad * radius});
            if (std::abs(v.x) < s.east + 9. && std::abs(v.z) < s.south + 9.)
                require(p.alt > s.at.alt + 51., s.name, "scripted flight above roof and local terrain");
        }
    }
}

void channel() {
    auto& bridge = site("Pont des Arts");
    auto fleet = riverFleet();
    double c = std::cos(bridge.angle * rad), s = std::sin(bridge.angle * rad);
    int upstream = 0, downstream = 0;
    // Project the actual boats into the crossing frame. Sample a full
    // circuit in quarter-second steps, with room for the sloping flanges.
    double gap = 100., margin = 100.;
    std::vector<Vehicle> boats;
    for (int i = 0; i < 12000; i++) {
        boats.clear();
        sailRivers(bridge.at, i * .25, boats);
        for (auto& v : boats) {
            double x = c * v.x + s * v.z, z = c * v.z - s * v.x;
            if (std::abs(x) > 29.)
                continue;
            if (std::abs(x) < 1.) {
                if (z < 0.)
                    upstream++;
                else
                    downstream++;
            }
            double cosYaw = std::cos(v.yaw - bridge.angle * rad),
                   sinYaw = std::sin(v.yaw - bridge.angle * rad);
            for (auto& u : fleet.at(v.model).vertices) {
                if (u.material == 7)
                    continue; // Wake mesh, at water level.
                double a = x + cosYaw * u.x - sinYaw * u.z;
                if (std::abs(a) > 6.1)
                    continue;
                double b = z + sinYaw * u.x + cosYaw * u.z;
                double distance = std::abs(std::abs(b) - 22.);
                gap = std::min(gap, 11. - 1.38 - distance);
                require(distance < 10., bridge.name, "steering near a pier");
                double crown = 3.21 + std::sqrt(18.06 * 18.06 - distance * distance) - 14.323;
                margin = std::min(margin, crown - .29 - u.y);
            }
        }
    }
    std::printf("Bridge clearance side %.2f m, top %.2f m, crossing samples %d/%d\n", gap, margin, upstream,
                downstream);
    require(upstream && downstream && gap > .32 && margin > .2, bridge.name,
            "both ferry lanes clear of stone and iron");
}
} // namespace
int main() {
    using namespace frog;
    try {
        size_t triangles = 0, bytes = 0;
        for (auto& s : parisLandmarks())
            triangles += geometry(s, bytes);
        std::printf("%zu triangles, %.2f MiB of vertex and index data\n", triangles, bytes / 1048576.);
        require(triangles <= 450000, "Paris", "triangle budget");
        require(cityLandmarks().size() <= maxSights, "Paris", "world capacity");
        for (auto& s : parisLandmarks()) {
            auto global = cityLandmarks();
            require(std::count_if(global.begin(), global.end(),
                                  [&](auto& item) { return item.name == s.name; }) == 1,
                    s.name, "sight registry");
        }
        profiles();
        courtyards();
        parcelReplacement();
        flightClearance();
        channel();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
