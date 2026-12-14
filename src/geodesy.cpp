#include "world.hpp"
#include "coast.hpp"
#include "airfields.hpp"
#include "lands_end.hpp"
#include <algorithm>
#include <stdexcept>

namespace frog {
double dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
double length(Vec3 v) {
    return std::sqrt(dot(v, v));
}
Vec3 unit(Vec3 v) {
    return v * (1 / std::max(1e-15, length(v)));
}
double smooth(double a, double b, double value) {
    double t = std::clamp((value - a) / (b - a), 0., 1.);
    return t * t * (3 - 2 * t);
}
Vec3 Tangent::world(Vec3 v) const {
    return east * v.x + up * v.y + south * v.z;
}
Vec3 Tangent::local(Vec3 v) const {
    return {dot(v, east), dot(v, up), dot(v, south)};
}
Tangent tangent(Geo p) {
    double lat = p.lat * rad, lon = p.lon * rad;
    double c = std::cos(lat), s = std::sin(lat), x = std::cos(lon), y = std::sin(lon);
    return {{-y, x, 0}, {x * c, y * c, s}, {x * s, y * s, -c}};
}
Vec3 position(double lat, double lon, double h) {
    return tangent({lat, lon, h}).up * (radius + h);
}
Geo geographic(Vec3 p) {
    return {std::atan2(p.z, std::hypot(p.x, p.y)) / rad, std::atan2(p.y, p.x) / rad, length(p) - radius};
}
Vec3 chart(Geo at) {
    return {radius * std::cos(centerLat * rad) * (at.lon - centerLon) * rad, at.alt,
            radius * (centerLat - at.lat) * rad};
}
Vec3 fromChart(Vec3 p) {
    return position(centerLat - p.z / (radius * rad),
                    centerLon + p.x / (radius * std::cos(centerLat * rad) * rad), p.y);
}
double elevation(std::span<const uint16_t> grid, double x, double z, double span) {
    if (grid.size() != resolution * resolution)
        throw std::invalid_argument("Invalid elevation grid");
    auto texel = [span](double p) {
        return std::clamp((p / span + .5) * resolution - .5, 0., resolution - 1.);
    };
    double tx = texel(x), tz = texel(z);
    int i = std::min(int(tx), resolution - 2), j = std::min(int(tz), resolution - 2);
    auto row = [&](int y) {
        int p = y * resolution + i;
        return std::lerp(double(grid[p]), double(grid[p + 1]), tx - i);
    };
    return std::lerp(row(j), row(j + 1), tz - j);
}
double globalHeight(std::span<const uint16_t> grid, Geo at) {
    if (grid.empty())
        return 0.;
    if (grid.size() != demWidth * demWidth / 2)
        throw std::invalid_argument("Invalid global elevation grid");
    // Pixel-centred equirectangular data. Only longitude wraps.
    const double x = (.5 + at.lon / 360.) * demWidth - .5;
    const double y = std::clamp((.5 - at.lat / 180.) * (demWidth / 2) - .5, 0., demWidth / 2. - 1.);
    int i = int(std::floor(x)), j = std::min(int(y), demWidth / 2 - 2);
    auto row = [&](int r) {
        auto values = grid.subspan(size_t(r) * demWidth, demWidth);
        return std::lerp(double(values[i & (demWidth - 1)]), double(values[(i + 1) & (demWidth - 1)]), x - i);
    };
    return std::lerp(row(j), row(j + 1), y - j);
}
double Terrain::surface(Geo at, double distance) const {
    auto refined = [&](double h) { return pages ? pages->refine(at, distance, h) : h; };
    auto graded=[&](double h){return airfields?airfields->height(at,distance,h):h;};
    if (!bay.empty()) {
        auto p = bayChart(at);
        double edge = std::max(std::abs(p.x), std::abs(p.z));
        if (edge < 12200.) {
            double h = elevation(bay, p.x, p.z, bayExtent) * .1;
            // Preserve the graded shoreline, submerged areas and the surveyed outcrops.
            if (h > .5)
                h = std::lerp(h, refined(h), smooth(.5, 3., h));
            if (!survey.empty())
                h = surveyHeight(survey, p.x, p.z, h);
            if (p.x > -7200. && p.x < -7020. && p.z > 1330. && p.z < 1720.)
                h = landsEnd::surface(p.x, p.z, h);
            if (edge <= 10800.)
                return graded(h);
            double base = globalHeight(planet, at);
            if (pages)
                base = pages->sample(at, distance, base);
            return graded(std::lerp(h, refined(base), smooth(10800., 12200., edge)));
        }
    }
    Vec3 p = chart(at);
    double edge = std::max(std::abs(p.x), std::abs(p.z));
    double base = 0;
    double outer = heights.empty() ? 1. : smooth(49000., 63000., edge);
    if (outer > 0.) {
        base = globalHeight(planet, at);
        if (pages)
            base = pages->sample(at, distance, base);
        if (outer == 1) {
            base = refined(base);
            return graded(objects ? objects->ground(at,base,distance) : base);
        }
    }
    double fine =
        detail.empty() ? 0. : (1. - smooth(9900., 12000., edge)) * (1. - smooth(9000., 20000., distance));
    double coarse = elevation(heights, p.x, p.z);
    if (fine > 0.)
        coarse = std::lerp(coarse, elevation(detail, p.x, p.z, detailExtent), fine);
    return graded(refined(std::lerp(coarse, base, outer)));
}
} // namespace frog
