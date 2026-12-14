#include "vector_wire.hpp"

namespace frog {
namespace vector_tile {
TileBuilder::TileBuilder(TileKey key) {
    constexpr int n = 1 << 14;
    if (key.z != 14 || key.x < 0 || key.x >= n || key.y < 0 || key.y >= n)
        wire::invalid();
    out.key = key;
    double step = 360. * rad / n;
    double lat = std::atan(std::sinh((n * .5 - key.y - .5) * step));
    out.origin = {lat / rad, (key.x + .5) * 360. / n - 180., 0.};
    out.span = radius * step * std::cos(lat);
    double s = std::sin(lat);
    vertical2 = .5 * step * s;
    vertical3 = step * step * (2. * s * s - 1.) / 6.;
    density.resize(side * side);
    streetDistance.resize(side*side,1.e8f);
    out.surface.resize(side*side);
    contact.resize(side * side);
    out.ground.resize(side * side * 4);
    out.channels.resize(side * side);
    for (size_t i = 3; i < out.ground.size(); i += 4)
        out.ground[i] = 128;
}
} // namespace vector_tile

VectorTile decodeVectorTile(TileKey key, std::span<const uint8_t> pbf, std::span<const uint8_t> survey,
                            CanopyPage canopy) {
    using namespace vector_tile;
    TileBuilder builder(key);
    if (!survey.empty()) {
        try {
            builder.survey(survey);
        } catch (const std::runtime_error&) {
            // A malformed optional page must not poison a good map tile.
            builder = TileBuilder(key);
        }
    }
    wire::decode(builder, pbf);
    builder.trimBuildings();
    builder.terraces();
    builder.finishBridges();
    builder.finishGround(canopy);
    if (!builder.streetCrowns.empty())
        builder.finishSurveyTrees();
    builder.finishStreets();
    return std::move(builder.out);
}
} // namespace frog
