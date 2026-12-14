#include "alamo.hpp"
#include "bay_houses.hpp"
#include "bay_profiles.hpp"
#include "mesh_builder.hpp"
#include "picking.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace frog;

void require(bool value, const char* why) {
    if (!value)
        throw std::runtime_error(why);
}

void matching() {
    require(alamo::replaces(-121.695f, 1886.461f, 22.1f) && !alamo::replaces(-121.695f, 1886.461f, 3.4f),
            "wrong Alamo Square source height");
    require(alamo::replaces(20.52f, 1848.33f, 12), "720 Steiner duplicated");
    require(alamo::replaces(28.42f, 1903.92f, 24), "700 Steiner duplicated");
    require(!alamo::replaces(20.52f, 1848.33f, 3) && !alamo::replaces(31.6f, 1903.92f, 24),
            "adjoining building removed");
    constexpr auto station = uint32_t(32788) | (37700u << 16u);
    constexpr uint32_t original = 0x11300024u;
    auto clipped = alamo::streetTree(station, original);
    require((clipped >> 30) == 3 && (clipped & 255u) < 30u &&
                (clipped & 0x3fffff00u) == (original & 0x3fffff00u),
            "lost inventory trunk or clearance");
    for (auto flags : {1u << 30, 2u << 30, 256u})
        require(alamo::streetTree(station, original | flags) == (original | flags),
                "conifer or palm replaced");
    require(alamo::streetTree(0u, original) == original, "unrelated tree replaced");

    // The known FNV-1a digest of 'abc' makes this independent of the baker.
    constexpr std::byte input[]{std::byte{'a'}, std::byte{'b'}, std::byte{'c'}};
    auto parse = [&](std::string bytes) {
        std::istringstream stream(bytes);
        return bay::decodeProfile(stream, 0x31424846u, input, 3, 3);
    };
    std::string valid("FHB1\003\000\000\000\013\351\107\032\051\052\053", 15);
    require(parse(valid) == std::vector<uint8_t>({41, 42, 43}), "valid overlay rejected");
    require(parse(valid.substr(0, 14)).empty() && parse(valid + "x").empty(), "wrong byte count accepted");
    for (int i : {0, 4, 8}) {
        auto copy = valid;
        copy[i] ^= 1;
        require(parse(copy).empty(), "mismatched overlay accepted");
    }
}

void housing() {
    uint32_t surface = 0x01123456u;
    bay::Residence queenAnne{41}, tract{28}, missing{};
    require(!missing.describe(0, 0, 0, 4, 8, 3, 10, surface) && surface == 0x01123456u, "legacy data path");
    require(queenAnne.height(9, 2) == 9 && queenAnne.height(6, 129) == 6 && queenAnne.height(6, 1) > 9,
            "reported height or floor count overwritten");
    auto style = queenAnne.describe(0, 16, 0x123456, 8, 8, 3, 10, surface);
    require(((style >> 4) & 7) == architecture::Siding && surface == 0x09123456u,
            "mapped colour or pitched roof");
    auto late = tract.describe(63u << 6, 256, 0, 6, 8, 3, 7, surface);
    require(((late >> 4) & 7) == architecture::Stucco && !(surface & 0x08000000u), "mapped flat roof");
    queenAnne.describe(0, 0, 0, 21, 11, 3, 12, surface);
    require(!(surface & 0x08000000u), "complex ear set exceeded draw budget");
}

void streetscape() {
    using namespace architecture;
    // A level fixture lets us check every driveway contact, independent
    // of optional user data and without duplicating a height grid.
    std::vector<uint16_t> dem(resolution * resolution, 636);
    Builder b;
    b.bayGround = dem;
    b.name = "Painted Ladies";
    alamo::paintedLadies(b);
    size_t main = 0, detail = 0, contacts = 0, panes = 0;
    bool labels[12]{};
    for (const auto& m : b.meshes) {
        require(m.name == b.name && !m.indices.empty(), "unpickable or empty grouping");
        (m.maxPixelMetres ? detail : main) += m.indices.size() / 3;
        for (const auto& v : m.vertices) {
            require(std::isfinite(v.x + v.y + v.z) && std::abs(v.x) < 60 && v.z > 1810 && v.z < 1935,
                    "outside block");
            if (v.material == porcelain && v.color >= 700 && v.color <= 722 && !(v.color & 1))
                labels[(v.color - 700) / 2] = true;
            if (v.material == sash) {
                require(v.v == 0.f || v.v == 1.f, "unscaled lining");
                ++panes;
            }
            if (m.maxPixelMetres > 0 && m.maxPixelMetres < .16f && v.material == apron && v.ny > .92f &&
                v.y > 63.6f && v.y < 64.f) {
                require(v.y < 63.78f, "driveway or tree surround suspended above terrain");
                ++contacts;
            }
        }
    }
    for (unsigned id : {0, 5, 6, 7, 8, 9, 10, 11})
        require(labels[id], "missing door number");
    require(contacts > 660 && panes > 800, "lost apron or glass");
    require(main <= 27200 && main + detail <= 82000, "block triangle budget");
    b.name = "Alamo Square Park";
    b.bayGround = {};
    alamo::parkHouse(b);
    CityPicker city;
    city.addLandmarks(b.meshes);
    auto parkEye = position(37.77603465, -122.43438495, 120.);
    auto lodge = city.intersect(parkEye, unit(parkEye) * -1.);
    require(lodge && lodge->name == "Alamo Square Park" && std::abs(38.1 - lodge->distance) < .44,
            "park building roof elevation");
    int i = 0;
    for (double u : {0., 7.05, 14.1, 21.14, 28.17, 35.28}) {
        auto at = fromBayChart({12.2 + .159 * u + .987 * 4., 150., 1848.9 + .987 * u - .159 * 4.});
        auto eye = position(at.lat, at.lon, at.alt);
        auto hit = city.intersect(eye, unit(eye) * -1.);
        require(hit && hit->name == "Painted Ladies" &&
                    std::abs((150 - hit->distance) - (75.37 + .661 * i)) < .33,
                "missed gable");
        ++i;
    }
    std::cout << main << " envelope triangles, " << detail << " close, " << contacts << " street vertices\n";
}
} // namespace

int main() {
    try {
        matching();
        housing();
        streetscape();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
