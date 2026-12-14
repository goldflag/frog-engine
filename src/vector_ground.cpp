#include "vector_internal.hpp"

namespace frog::vector_tile {
namespace {
constexpr int road = 0, water = 1, green = 2, shade = 3, exclude = 4;
constexpr uint8_t residential = 15, school = 28, noTrees = 255;
struct Ink {
    int channel = -1;
    int strength = 255;
    int trees = 0; // Crown probability in a candidate cell, scaled by 255
    int priority = 0;
};
Ink fill(const Attributes& a) {
    auto k = a.kind, s = a.detail;
    switch (a.layer) {
    case Layer::buildings:
        return {shade};
    case Layer::water:
        return {water};
    case Layer::cover:
        if (k == "wood" || s == "forest" || s == "wood")
            return {green, 238, 240, 9};
        if (s == "park" || s == "garden")
            return {green, 192, 86, 3};
        if (s == "flowerbed")
            return {green, 150, noTrees, 10};
        if (s == "orchard")
            return {green, 162, 136, 7};
        if (s == "scrub" || k == "scrub")
            return {green, 168, 80, 8};
        // Explicit lawns enclosed by a park are open turf. Soft
        // woodland is a separate cover, even when polygons overlap.
        if (s == "grass")
            return {green, 188, 0, 5};
        if (s == "grassland" || s == "meadow" || k == "grass")
            return {green, 165, 23, 4};
        if (k == "wetland")
            return {green, 98, 18, 6};
        if (k == "farmland")
            return {green, 62, 0, 4};
        break;
    case Layer::landuse:
        if (k == "pitch" || k == "playground" || k == "stadium" || k == "track" || k == "railway")
            return {exclude};
        if (k == "recreation_ground" || k == "cemetery")
            return {green, 150, 65, 2};
        if (k == "residential")
            return {green, 12, residential, 1};
        if (k == "school" || k == "university")
            return {green, 14, school, 2};
        break;
    case Layer::aeroway:
        if (k == "runway" || k == "taxiway" || k == "apron" || k == "helipad")
            return {road, 183, noTrees};
        if (k == "aerodrome" || k == "heliport")
            return {exclude};
        break;
    case Layer::transportation:
        if (k == "bridge" || k == "pier")
            return {road, 242};
        if (k == "path" || k == "service")
            return {road, 133};
        break;
    case Layer::waterway:
        return {water};
    }
    return {};
}
double halfWidth(const Attributes& a) {
    auto k = a.kind;
    if (a.layer == Layer::aeroway)
        return k == "runway" ? 19. : k == "taxiway" ? 8. : 0.;
    if (a.layer == Layer::waterway) {
        if (k == "river")
            return 6.5;
        if (k == "canal")
            return 3.4;
        if (k == "stream")
            return 1.25;
        return 0.;
    }
    if (a.layer != Layer::transportation)
        return 0.;
    if (k == "motorway")
        return 7.4;
    if (k == "trunk")
        return 6.8;
    if (k == "primary")
        return 6.4;
    if (k == "secondary")
        return 5.8;
    if (k == "tertiary")
        return 5.;
    if (k == "minor" || k == "bridge")
        return 3.8;
    if (k == "service")
        return 2.2;
    if (k == "track" || k == "rail" || k == "transit")
        return 1.4;
    if (k == "path") {
        if (a.detail == "cycleway" || a.detail == "pedestrian")
            return 1.3;
        if (a.detail == "footway" || a.detail == "steps")
            return 1.05;
        if (a.detail == "path")
            return .74;
    }
    return 0.;
}
int clampPixel(double p) {
    return std::clamp(int(std::floor(p)), 0, side - 1);
}

// Lines use the nearest point on a finite segment rather than drawing
// independent strips, so bends and terminal caps stay round.
void stroke(TileBuilder& b, Vertex a, Vertex end, double width, Ink ink, uint32_t line, bool watercourse) {
    double dx = end.x - a.x, dy = end.y - a.y;
    double len2 = dx * dx + dy * dy;
    if (len2 < 1.e-12)
        return;
    double scale = 1. / len2;
    // Extend the index past the paint to include the footway. No part of
    // this apron is written to the filtered aerial road mask.
    bool brook = ink.channel == water && !watercourse;
    if (brook && b.out.basins.empty())
        b.out.basins.resize(side * side);
    double paintRadius = width + .5;
    bool path = line && (b.out.streets[line - 1].traits & 4095u) < 270u;
    double r = paintRadius + (line ? 1. + (path ? 0. : 5.5 / b.metresPerPixel()) : 0.);
    double setback = path ? 2.42 / b.metresPerPixel() : 0.;
    int low = clampPixel(std::min(a.y, end.y) - r), high = clampPixel(std::max(a.y, end.y) + r);
    b.charge(high - low + 1);
    for (int y = low; y <= high; y++) {
        double v = y + .5 - a.y;
        double p = a.x, q = end.x;
        if (std::abs(dy) > r) {
            p = a.x + dx * std::clamp((v - r) / dy, 0., 1.);
            q = a.x + dx * std::clamp((v + r) / dy, 0., 1.);
        }
        int west = clampPixel(std::min(p, q) - r), east = clampPixel(std::max(p, q) + r);
        b.charge(east - west + 1);
        for (int x = west; x <= east; x++) {
            double u = x + .5 - a.x;
            double t = std::clamp((u * dx + v * dy) * scale, 0., 1.);
            double deltaX = u - t * dx, deltaY = v - t * dy;
            double dist2 = deltaX * deltaX + deltaY * deltaY;
            if (dist2 >= r * r)
                continue;
            double distance = std::sqrt(dist2);
            if (line) {
                size_t index = side * y + x;
                // Wider roads win in an overlap. A crossing side path
                // should not cut a narrow gap across a wider carriageway.
                float score = float(distance - width + setback);
                if (score < b.streetDistance[index]) {
                    b.streetDistance[index] = score;
                    b.out.surface[index] = (b.out.surface[index] & 0xffff0000u) | line;
                }
            }
            if (distance >= paintRadius)
                continue;
            auto value = uint8_t(std::min({1., 2 * width, paintRadius - distance}) * ink.strength + .5);
            auto& channel = b.out.ground[4 * (side * y + x) + ink.channel];
            channel = std::max(channel, value);
            if (ink.channel == water && value > 100)
                b.out.ground[4 * (side * y + x) + green] = 255;
            if (brook && value && b.out.basins[side * y + x] == 0)
                b.out.basins[side * y + x] = streamBed;
            if (watercourse) {
                auto& coverage = b.out.channels[side * y + x];
                coverage = std::max(coverage, value);
            }
        }
    }
}
void lamp(TileBuilder& b, Vertex p) {
    // A small disc of radiance, sampled bilinearly on the ground.
    double scale = std::max(1.15, 4.8 / b.metresPerPixel());
    int west = clampPixel(p.x - scale), east = clampPixel(p.x + scale);
    int low = clampPixel(p.y - scale), high = clampPixel(p.y + scale);
    b.charge((east - west + 1) * (high - low + 1));
    for (int y = low; y <= high; y++)
        for (int x = west; x <= east; x++) {
            double dx = x + .5 - p.x, dy = y + .5 - p.y;
            double power = 1. - (dx * dx + dy * dy) / (scale * scale);
            if (power <= 0)
                continue;
            auto& channel = b.out.ground[4 * (side * y + x) + shade];
            channel = std::max(channel, uint8_t(128 + 127 * power));
        }
}
} // namespace

void TileBuilder::line(const Attributes& a, std::span<const Vertex> path) {
    if (a.layer == Layer::transportation && (a.bridge || a.layerIndex > 0 || a.kind == "bridge"))
        bridgePath(a, path);
    double half = halfWidth(a);
    if (!half)
        return;
    double width = half / metresPerPixel();
    bool river = a.layer == Layer::waterway;
    bool airfield = a.layer == Layer::aeroway;
    bool lit = !river && !airfield && half > 2.5;
    double spacing = (half > 5 ? 31. : 42.) / metresPerPixel();
    double next = spacing * (.2 + .6 * (recipe(a.id) & 255u) / 255.);
    int lane = 1;
    double along = 0.;
    bool restricted = a.kind == "path" ? a.detail == "steps" || a.bridge || a.layerIndex > 0 : a.oneWay;
    const uint32_t traits = uint32_t(std::lround(half * 200.)) | (restricted ? 1u << 12 : 0u) |
        (a.kind=="rail" || a.kind=="transit" ? 1u<<13 : 0u) |
        (airfield ? 1u<<14 : 0u) | (a.kind=="motorway" || a.kind=="trunk" ? 1u<<15 : 0u);
    auto pack = [](Vertex p) {
        auto component = [](double x) { return uint32_t(std::clamp((x+128.)*64.+.5, 0.,65535.)); };
        return component(p.x) | (component(p.y)<<16);
    };
    for (size_t i = 1; i < path.size(); ++i) {
        auto p = path[i - 1], q = path[i];
        double dx = q.x - p.x, dy = q.y - p.y;
        double length = std::sqrt(dx * dx + dy * dy);
        if (length < 1.e-6) continue;
        uint32_t line = 0;
        if (!river && out.streets.size() < maxStreetLines && pack(p) != pack(q)) {
            // Eight metre paint cadence divides the 1024 m phase period.
            auto phase = uint32_t(std::fmod(along,1024.)*64.);
            out.streets.push_back({pack(p), pack(q), traits | (phase << 16), recipe(a.id)});
            streetDetails.push_back({uint8_t(std::max(a.layerIndex, int(a.bridge))), a.paving,
                                     a.detail == "tram" || a.detail == "steps"});
            line = uint32_t(out.streets.size());
        }
        along += length * metresPerPixel();
        stroke(*this, p, q, width, {river ? water : road, airfield ? 183 : river || half >= 2. ? 255 : 153},
               line, river && (a.kind == "river" || a.kind == "canal"));
        if (!lit)
            continue;
        for (; next < length; next += spacing) {
            double edge = lane * (width + .7 / metresPerPixel());
            lamp(*this, {p.x + (next * dx - edge * dy) / length, p.y + (next * dy + edge * dx) / length});
            lane = -lane;
        }
        next -= length;
    }
}

void TileBuilder::polygon(const Attributes& attrs, const Polygon& polygon, const Building* surveyPrint) {
    auto ink = fill(attrs);
    if (ink.channel < 0)
        return;
    // Water and terrestrial vegetation are mutually exclusive. The blue
    // byte carries wave shelter on water, preserving the four-channel page.
    bool channel = ink.channel == water && (attrs.kind == "ocean" || attrs.kind == "river" ||
                                             attrs.kind == "canal" || attrs.kind == "dock");
    if (ink.channel == green && vegetation.empty())
        vegetation.resize(side*side);
    bool inland = attrs.layer == Layer::water &&
                  (attrs.kind == "lake" || attrs.kind == "pond" || attrs.kind == "basin" ||
                   attrs.kind == "reservoir" || attrs.kind == "swimming_pool");
    if (inland && out.basins.empty())
        out.basins.resize(side * side);
    out.ocean |= ink.channel == water && attrs.kind == "ocean";
    int shelter = attrs.kind == "ocean" ? 0 : channel ? 255 : 163;
    bool plaza = attrs.layer == Layer::transportation && attrs.kind == "path" &&
                 attrs.paving != Paving::loose && !attrs.bridge && !attrs.layerIndex;
    uint32_t paving = plaza ? streetRegion(out.origin) : 0;
    uint32_t skyline=0;
    if (attrs.layer == Layer::buildings) {
        if (!surveyPrint) {
            if (!lots.empty() && surveyFootprint(polygon, false))
                return;
            auto count = out.buildings.size();
            building(attrs, polygon);
            if (out.buildings.size() > count)
                surveyPrint = &out.buildings.back();
        }
        if (surveyPrint) {
            uint32_t height = uint32_t(std::clamp(surveyPrint->center.y * 2.f + .5f, 1.f, 2047.f));
            skyline = (height << 21) | ((surveyPrint->seed & 31u) << 16);
        }
    }
    if (attrs.layer == Layer::transportation && attrs.kind == "bridge")
        bridgeOutline(attrs, polygon.ring(0));
    scan(polygon, [&](int j, int west, int east, float a, float b) {
        for (int x = west; x < east; x++) {
            int index = (j / 2) * side + x;
            // Playing fields and airfields always exclude trees.
            if (ink.channel == exclude) {
                density[index] = noTrees;
                continue;
            }
            float blend = std::min(b, float(x + 1)) - std::max(a, float(x));
            if (ink.channel == green) {
                // The channel encodes a vegetation class. Accumulating
                // several different fills would turn a grass lawn
                // inside a park into a forest, regardless of order.
                auto& cell=vegetation[index];
                int prev=cell>>8;
                if (ink.priority<prev || blend<=.001f)
                    continue;
                int old=prev==ink.priority ? cell&255 : 0;
                int paint=std::min(ink.strength,old+int(blend*ink.strength*.5f+.5f));
                cell=uint16_t((ink.priority<<8)|paint);
                if(density[index]!=noTrees){
                    if(prev!=ink.priority)density[index]=0;
                    if(blend>.3f)density[index]=std::max(density[index],uint8_t(ink.trees));
                }
                continue;
            }
            // The skyline's swatch is unused where height is zero.
            // A real roof always wins, regardless of feature order.
            if (plaza && blend > .17f && !(out.surface[index] >> 21)) {
                auto& cell = out.surface[index];
                uint32_t coverage = std::min(3u, (cell >> 19) + (blend > .8f ? 2u : 1u));
                cell = (cell & 65535u) | (paving << 16) | (coverage << 19);
            }
            if (skyline && blend>.28f) {
                auto& sample=out.surface[index];
                sample=std::max(sample,skyline | (sample&65535u));
            }
            auto& dst = ink.channel == shade ? contact[index] : out.ground[4 * index + ink.channel];
            dst = uint8_t(std::min(255, int(dst) + int(blend * ink.strength * .5f + .5f)));
            if (channel) {
                auto& coverage = out.channels[index];
                coverage = uint8_t(std::min(255, int(coverage) + int(blend * 127.5f + .5f)));
            }
            if (inland && blend > .2f)
                out.basins[index] = 1;
            if(ink.channel==water && blend>.2f && shelter){
                auto& blue=out.ground[4*index+green];
                blue=std::max(blue,uint8_t(shelter));
            }
            if (ink.trees && blend > .3f)
                density[index] = std::max(density[index], uint8_t(ink.trees));
        }
    });
}

void TileBuilder::finishGround(CanopyPage canopy) {
    for (size_t i=0;i<vegetation.size();i++) {
        auto& dst=out.ground[4*i+green];
        if (out.ground[4*i+water]<128)
            dst=std::max(dst,uint8_t(vegetation[i]&255));
    }
    // Contact darkness extends just outside the footprint. Preserve lamps
    // in the upper half of alpha for the night shader.
    for (int y = 1; y < side - 1; y++)
        for (int x = 1; x < side - 1; x++) {
            int i = y * side + x;
            auto& alpha = out.ground[i * 4 + shade];
            if (alpha > 128)
                continue;
            int sum = contact[i - side] + contact[i + side] + contact[i - 1] + contact[i + 1];
            alpha = uint8_t(128 - ((contact[i] * 4 + sum) >> 5));
        }
    int count = std::min(181, std::max(1, int(out.span / 9.7)));
    double cell = double(side) / count;
    uint64_t tile = (uint64_t(out.key.y) << 46) | (uint64_t(out.key.x) << 32);
    // Differentiate lowland tropical woodland, mixed temperate cover
    // and the higher evergreen fraction of a boreal stand. Detailed
    // regional inventories supersede these inferred species.
    double latitude = std::abs(out.origin.lat);
    int cone = int(3 + 87 * smooth(25., 48., latitude) + 107 * smooth(48., 62., latitude));
    // Keep the independent street census, surveyed park and intentional
    // plantings intact. Dense canopy observations replace only inferred
    // woodland and weak residential and campus priors on a surveyed page.
    if (VectorTree::censusPage(out.key) || !streetCrowns.empty())
        canopy = {};
    uint32_t variation = VectorTree::censusPage(out.key) ? ~1023u : ~511u;
    auto urban = [](int growth) { return growth == residential || growth == school; };
    auto inferred = [&](int growth) { return urban(growth) || growth > 145; };
    auto clear = [&](int i) {
        return !contact[i] && out.ground[4 * i + road] <= 14 && out.ground[4 * i + water] <= 20;
    };
    for (int y = 0; y < count; y++)
        for (int x = 0; x < count; x++) {
            uint64_t key = tile | uint64_t(y * count + x);
            uint32_t seed = recipe(key);
            Vertex p{cell * (x + .13 + .74 * (seed & 255u) / 255.),
                     cell * (y + .13 + .74 * ((seed >> 8) & 255u) / 255.)};
            int i = int(p.y) * side + int(p.x);
            int growth = density[i];
            if (growth == noTrees || (canopy && inferred(growth)) || growth <= int((seed >> 16) & 255u))
                continue;
            // Exclude collisions with paved surfaces, water, and roof outlines.
            if (!clear(i))
                continue;
            uint32_t traits = recipe(key ^ 0xba91987399ae7f17ull);
            uint32_t height =
                uint32_t((growth > 145 ? 43 : 24) + (traits & 255u) * (growth > 145 ? 54 : 33) / 255u);
            bool conifer = growth > 145 && int((traits >> 8) & 255u) < cone;
            // A mature wooded polygon suggests overlapping crowns.
            // Vary their spread independently from the species sample.
            uint32_t spread = (growth > 145 ? 4u : 1u) + ((traits >> 18) & 3u);
            traits = (traits & ~0xe000u) | (spread << 13);
            out.trees.push_back({local(p), (traits & variation) | uint32_t(conifer) << 8 | height});
        }
    static_assert(181u * 181u <= maxVectorTrees);
    if (!canopy)
        return;
    // Surveyed woodland supplies the understory mask on unclassified
    // land. Keep the existing maps of every explicit land use.
    auto unclassified = [&](int i) {
        return density[i] == 0 && (vegetation.empty() || vegetation[i] == 0);
    };
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x) {
            int i = y * side + x;
            int bit = (y / 2) * CanopyPage::width + (x / 2);
            if ((canopy.woodland[bit >> 3] & (1u << (bit & 7))) && unclassified(i) && clear(i))
                out.ground[4 * i + green] = 238;
        }
    // Leave room for other inferred plantings. Thin across the whole
    // sheet rather than running out of space along its southern edge.
    size_t keep = std::min(canopy.crowns.size(), maxVectorTrees - out.trees.size());
    for (size_t k = 0; k < keep; ++k) {
        uint32_t record = canopy.crowns[k * canopy.crowns.size() / keep];
        uint32_t x = record & 1023u, y = (record >> 10) & 1023u;
        int i = int(y / 2) * side + int(x / 2);
        if (density[i] == noTrees || (!inferred(density[i]) && !unclassified(i)) || !clear(i))
            continue;
        uint32_t key = recipe(tile | (record & 0xfffffu));
        // Jitter within one measured cell without crossing a boundary.
        Vertex p{.5 * (x + .15 + .70 * (key & 255u) / 255.),
                 .5 * (y + .15 + .70 * ((key >> 8) & 255u) / 255.)};
        uint32_t height = (record >> 20) & 255u, spread = (record >> 28) & 7u;
        if (height < 8 || height > 231 || (urban(density[i]) && height < 20))
            continue;
        uint32_t traits = (key & 0xffff1c00u) | (spread << 13) | height;
        out.trees.push_back({local(p), traits});
    }
}
} // namespace frog::vector_tile
