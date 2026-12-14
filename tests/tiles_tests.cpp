#include "tiles.hpp"
#include <iostream>
#include <set>
#include <stdexcept>
using namespace frog;
namespace {
void require(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}
void checkCoverage() {
    for (double lat : {-83., -36., 0., 44., 82.})
        for (double lon : {-180., 0., 23., 179.999})
            for (double altitude : {200., 4500., 70000., 370000.}) {
                Camera cam{position(lat, lon, altitude), 110 * rad, -38 * rad};
                auto keys = selectTiles(cam, 1440, 900);
                require(!keys.empty() && keys.size() <= requestLimit, "bounded request window");
                std::set<int> pages;
                auto centre = mercator({lat, lon, altitude}, minZoom);
                bool hasCentre = false;
                for (auto k : keys) {
                    require(k.z >= minZoom && k.z <= maxZoom && k.x >= 0 && k.x < (1 << k.z) && k.y >= 0 &&
                                k.y < (1 << k.z),
                            "valid XYZ");
                    require(pages.insert(pageIndex(k)).second, "no page collisions");
                    if (k == TileKey{minZoom, int(centre.x), int(centre.y)})
                        hasCentre = true;
                }
                require(hasCentre, "coverage under the eye");
            }
    require(!selectTiles(tour(6, 14), 1440, 900).empty(), "request before local mesh appears");
    require(selectTiles(tour(5, 0), 1440, 900).empty(), "no requests from space");
    require(selectTiles(tour(1, 0), 1440, 900).empty(), "no redundant requests over the inset");
    require(!selectTiles(tour(7, 70), 1440, 900).empty(), "Milan uses streamed tiles");
    require(selectTiles({position(90., 0, 2000.)}, 1440, 900).empty(), "pole fallback");
    require(overviewAltitude({46.55, 8., 18000.}, true, nullptr) == 18000., "resident Alps overview");
    require(overviewAltitude({12., -55., 18000.}, true, nullptr) > 1000000., "uncached regional overview");
    auto east = mercator({0., 180., 0.}, 13), west = mercator({0., -180., 0.}, 13);
    require(east.x == west.x && east.y == 4096, "wrap and equator");
}
} // namespace
int main() {
    checkCoverage();
    std::cout << "Tile selection passed\n";
}
