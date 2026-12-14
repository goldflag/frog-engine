#include "central_park.hpp"
#include "city_stream.hpp"
#include "park_survey.hpp"
#include "pedestrians.hpp"
#include "picking.hpp"
#include "tile_fixture.hpp"

#include <cmath>

namespace {
using namespace test_tiles;
constexpr TileKey southPark{14, 4825, 6156};
constexpr auto n = vectorGroundSide;

Geo location(const Sight& site, double x, double z, double height = 0.) {
    auto a = site.angle * rad, c = std::cos(a), s = std::sin(a);
    return {site.at.lat - (s * x + c * z) / (radius * rad),
            site.at.lon + (c * x - s * z) / (radius * rad * std::cos(site.at.lat * rad)), height};
}
Vec3 point(Geo g) {
    return position(g.lat, g.lon, g.alt);
}
const Sight& site(std::string_view name) {
    for (auto& s : centralParkLandmarks())
        if (s.name == name)
            return s;
    throw std::runtime_error("missing park landmark");
}
void geometry() {
    size_t budget = 0;
    auto chart = cityLandmarks();
    require(chart.size() <= maxSights, "landmark uniform exceeded");
    for (auto& s : centralParkLandmarks()) {
        require(std::count_if(chart.begin(), chart.end(), [&](auto& v) { return v.name == s.name; }) == 1,
                "duplicate or unregistered park landmark");
        require(s.lake.has_value(), "missing lake anchor");
        auto mesh = makeLandmark(s);
        require(!mesh.indices.empty() && mesh.indices.size() % 3 == 0, "bad index buffer");
        auto pt = [&](size_t i) {
            auto v = mesh.vertices.at(mesh.indices.at(i));
            return Vec3{v.x, v.y, v.z};
        };
        double top = 0.;
        for (auto& v : mesh.vertices) {
            top = std::max(top, double(v.y));
            require(std::isfinite(v.x + v.y + v.z + v.u + v.v) &&
                        std::abs(std::hypot(v.nx, v.ny, v.nz) - 1.) < 1.e-3,
                    "bad vertex");
        }
        require(top > s.at.alt * .8 && top < s.at.alt * 1.2, "wrong height");
        for (size_t i = 0; i < mesh.indices.size(); i += 3) {
            auto v = pt(i);
            require(length(architecture::cross(pt(i + 1) - v, pt(i + 2) - v)) > 1.e-8, "degenerate face");
        }
        budget += mesh.indices.size() / 3;
    }
    require(budget <= 225000, "park triangle budget");
    std::cout << chart.size() << " sites, " << budget << " Central Park triangles\n";
}
void models() {
    for (auto name : {"Bow Bridge", "Gapstow Bridge"}) {
        auto& s = site(name);
        auto q = centralParkWalk(s.at);
        require(q && q->height > 3. && q->height < 5., "walkable deck");
        require(!centralParkWalk(location(s, 6., 0.)), "bank overreach");
        // The picker must use the supplied water datum even if it differs
        // from the raw DEM. A horizontal ray beneath the crown stays clear.
        auto eye = point(location(s, 0., 0., 31.));
        auto dir = tangent(s.at).up * (-1.);
        auto hit = pickLandmark(s, {}, eye, dir, 0, 18.);
        require(hit && hit->name == name && std::abs(hit->distance - (13. - q->height)) < .083, "deck pick");
        auto under = point(location(s, -5., 0., 19.)), exit = point(location(s, 5., 0., 19.));
        require(!pickLandmark(s, {}, under, unit(exit - under), 0, 18.), "blocked arch");
    }
    auto& plaza = site("Bethesda Fountain");
    auto mall = [&](double z) { return centralParkWalk(location(plaza, -1.09, z)); };
    require(mall(65.) && mall(65.)->height < 1. && mall(104.) && mall(104.)->height > 5., "arcade elevation");
    auto& t = site("Bethesda Terrace");
    auto entrance = point(location(t, 0., -18., 22.));
    auto exit = point(location(t, 0., 20., 22.));
    auto hit = pickLandmark(t, {}, entrance, unit(exit - entrance), 0, 20.);
    require(!hit || hit->distance > 36., "arcade route through portals");
    require(centralParkWalk(location(site("Loeb Boathouse"), -12., 14.)).has_value(), "gallery floor");
    require(!centralParkMasonry({48., 2., 0.}) && !centralParkWalk({48., 2., 0.}), "out of region");
}
void routes(const VectorTile& tile) {
    auto paths = centralParkRoutes(tile);
    require(paths.size() >= 10, "missing park walks");
    for (auto& path : paths) {
        require(path.length >= 5. && path.speed > 0. &&
                    std::abs(std::hypot(path.axis.x, path.axis.z) - 1) < .001,
                "invalid promenade");
        for (double t = 0.; t <= path.length; t += .37)
            for (double e : {-.93, 0., .93}) {
                Point p{float(path.start.x + t * path.axis.x - e * path.axis.z),
                        float(path.start.z + t * path.axis.z + e * path.axis.x)};
                Geo at = tileLocation(tile, p);
                require(centralParkMasonry(at) && centralParkWalk(at), "walk leaves the modelled floor");
            }
    }
    VectorTile another{};
    another.key = {14, 4826, 6156};
    require(centralParkRoutes(another).empty(), "duplicate walks on a neighbouring page");
}
template <class Payload> Payload readPage(const fs::path& parent, TileKey key) {
    Scratch scratch;
    TileReader<Payload> reader(scratch.path, false, 0, parent);
    std::array<TileKey, 1> requested{key};
    reader.request(requested);
    std::optional<Payload> tile;
    waitFor(
        [&] {
            tile = reader.pop();
            return tile.has_value();
        },
        "park seed was not decoded");
    return std::move(*tile);
}
void survey(const fs::path& data) {
    auto file = data / "central-park.bin";
    if (!fs::is_regular_file(file))
        return; // optional in source-only builds
    ParkSurvey dem, canopy;
    require(dem.load(file, false) && canopy.load(file, true), "invalid packaged survey");
    auto h = readPage<TilePixels>(data / "starter", southPark);
    auto sample = [&](Geo at) {
        auto uv = mercator(at, 14);
        auto i = int((uv.x - southPark.x) * 256), j = int((uv.y - southPark.y) * 256);
        return h.heights.at(j * 256 + i) / double(TilePixels::unitsPerMetre);
    };
    require(std::abs(sample(site("Bethesda Terrace").at) - 16.75) < .33, "arcade grade not installed");
    require(std::abs(sample(*site("Gapstow Bridge").lake) - 9.46) < .62, "Pond datum");
    auto tile = readPage<VectorTile>(data / "vectors", southPark);
    routes(tile);
    // The rink follows the hill contour. Its grouped 5 m outline once
    // became an eleven-storey office building in the Gapstow sightline.
    bool rink = false, measured = false;
    for (auto& b : tile.buildings) {
        Geo p = tileLocation(tile, {b.center.x, b.center.z});
        if (std::abs(p.lat - 40.7682) < .0002 && std::abs(p.lon + 73.9744) < .0002) {
            require(b.center.y <= 6.f, "Wollman Rink grew office floors");
            rink = true;
        }
        if (std::abs(p.lat - 40.76794) < .0001 && std::abs(p.lon + 73.97409) < .0001)
            measured |= b.center.y == 4.f;
    }
    require(rink && measured, "missing pavilion or changed tagged height");
    auto at = [&](Geo p) {
        auto uv = mercator(p, 14);
        return size_t((uv.y - southPark.y) * n) * n + size_t((uv.x - southPark.x) * n);
    };
    require(!tile.ground.at(at(site("Bethesda Fountain").at) * 4 + 1), "mapped basin doubled the fountain");
    require(!tile.basins.empty() && tile.basins.at(at(*site("Bow Bridge").lake)), "lake removed");
    require(tile.trees.size() < maxVectorTrees && tile.trees.size() > 1000, "tree budget or empty page");
    auto count = tile.trees.size();
    canopy.apply(tile);
    require(count == tile.trees.size(), "reapplying the survey duplicated crowns");
    for (auto tree : tile.trees)
        require(!centralParkMasonry(tileLocation(tile, tree.center)), "crown on a deck");
    for (auto& edge : tile.lakeEdges) {
        Point mid{.5f * (edge.a.x + edge.b.x), .5f * (edge.a.z + edge.b.z)};
        require(!centralParkMasonry(tileLocation(tile, mid)), "bank scatter on a deck");
    }
    // Both readers must fall back to the original tile if the optional
    // survey is unavailable, truncated or corrupted.
    Scratch scratch;
    auto bad = scratch.path / "bad.bin";
    require(!dem.load(bad, false), "missing survey accepted");
    write(bad, {'F', 'C', 'P', '1'});
    require(!dem.load(bad, false), "truncated survey accepted");
    std::ifstream src(file, std::ios::binary);
    Bytes damaged(std::istreambuf_iterator<char>(src), {});
    if (damaged.at(3) == '2') {
        size_t shrubs = 0;
        std::array<size_t, 8> spreads{};
        for (auto& tree : tile.trees) {
            if ((tree.traits & 1023u) >= 15u)
                continue;
            require((tree.traits & 255u) >= 4, "invalid shrub height");
            shrubs++;
            spreads[(tree.traits >> 13) & 7]++;
        }
        require(shrubs > 2000 && std::all_of(spreads.begin(), spreads.end(), [](size_t n) { return n > 5; }),
                "lost understorey or uniform shrub spread");
    }
    // Exercise the profile decoder after the checksum guard and verify
    // compatibility with a legacy survey that supplies only tree height.
    auto one = [&](uint8_t version, uint16_t height) {
        constexpr size_t cells = 208 * 1024;
        Bytes data(damaged.begin(), damaged.begin() + 16 + cells * 2 + 6);
        data[3] = version;
        data[8] = 1;
        data[9] = data[10] = data[11] = 0;
        data[data.size() - 2] = uint8_t(height);
        data.back() = uint8_t(height >> 8);
        uint32_t hash = 2166136261u;
        for (size_t i = 16; i < data.size(); i++)
            hash = (hash ^ data[i]) * 16777619u;
        for (unsigned i = 0; i < 4; i++)
            data[12 + i] = uint8_t(hash >> (8 * i));
        write(bad, data);
        return canopy.load(bad, true);
    };
    require(one('1', 60) && !one('1', 0x104) && !one('0', 60), "legacy profile");
    require(one('2', 0x704) && !one('2', 0x703) && !one('2', 0x804) && !one('2', 181),
            "invalid shrub or crown profile");
    damaged.back() ^= 1;
    write(bad, damaged);
    require(!canopy.load(bad, true) && !dem.load(bad, false), "checksum not checked");
    std::fill(h.heights.begin(), h.heights.end(), 120);
    dem.apply(h);
    require(std::all_of(h.heights.begin(), h.heights.end(), [](auto v) { return v == 120; }),
            "failed reload kept stale terrain");
    tile.trees.clear();
    canopy.apply(tile);
    require(tile.trees.empty(), "failed reload kept stale trees");
}
} // namespace
int main(int argc, char** argv) {
    try {
        geometry();
        models();
        if (argc == 2)
            survey(argv[1]);
    } catch (std::exception& e) {
        std::cerr << "Central Park: " << e.what() << '\n';
        return 1;
    }
}
