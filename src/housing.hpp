#pragma once
#include "regions.hpp"

namespace frog::architecture {
// A row of narrow frontages along one ridge has a very different skyline
// from the same row of detached, end-on gables. Keep the measured outline
// and change only the roof frame. Shape and pitch are estimated, not tags.
inline void fitHouse(Geo at, Location site, uint32_t seed, unsigned corners, float area, bool inferred,
                     Material& shell, float& height, Point& axis, float& length, float& depth) {
    Region city = site.region;
    bool english = city == Britain, japanese = city == Japan, american = city == NorthAmerica;
    bool tile = city == Italy || city == Mediterranean;
    bool north = city == Nordic || city == Continental;
    if (!(english || japanese || american || tile || north) || site.business > .68f ||
        std::min(length, depth) < 1.48f || area < 22.f || height < 3.f || (!inferred && height > 16.8f))
        return;
    bool row = english && corners == 4 && length > 13.f && depth < 7.6f && length > 2.34f * depth &&
               length < 52.f && area < 1350.f;
    if (!row && (area > 319.f || length > 15.5f || (!inferred && height < 4.f)))
        return;
    bool narrow = english && length > 1.26f * depth && depth < 4.4f && length > 3.6f && length < 9.65f;
    uint32_t pattern = recipe((uint64_t(seed) << 24) | 0x6c6f74);
    unsigned roll = pattern % 100;
    unsigned rate = english    ? (narrow || row ? 96 : 84)
                    : japanese ? (site.urban > .64f ? 75 : 90)
                    : american ? (site.traditional > .8f ? 92 : 84)
                    : tile     ? 88
                               : 81;
    if (roll >= rate) {
        // Leave a mix of sheds, flat roofs and the ordinary inset caps.
        shell.paint &= ~(1u << 27);
        return;
    }
    if (narrow) {
        axis = {-axis.z, axis.x};
        std::swap(length, depth);
    }
    float q = float((pattern >> 18) & 255u) / 255.f;
    float v = float((pattern >> 10) & 255u) / 255.f;
    float u = float((seed >> 5) & 255u) / 255.f;
    bool newEngland = american && site.traditional > .8f;
    // Even a two-storey dwelling needs a full upper floor below the
    // eaves. Respect mapped overall heights, including the roof itself.
    float slope = english      ? .54f + .15f * q
                  : japanese   ? .335f + .17f * q
                  : tile       ? .285f + .151f * q
                  : newEngland ? .65f + .28f * q
                  : north      ? .61f + .29f * q
                               : .43f + .32f * q;
    float maximum = english ? 3.48f : japanese || tile ? 2.73f : 4.41f;
    if (!inferred)
        maximum = std::min(maximum, height * .278f);
    float rise = std::min(depth * slope, maximum);
    // A pair of knees trims the ends of a rectangular ridge. On irregular
    // outlines each triangular ear is already split at the ridge. Leave
    // those gabled so the roof still closes exactly against every return.
    unsigned hips = japanese ? 56 : tile ? 72 : newEngland ? 14 : american ? 54 : north ? 23 : 51;
    bool hip = corners == 4 && !narrow && !row && ((pattern >> 8) % 100) < hips;
    float end = hip ? std::min(.479f, depth / (2.f * length) * (.81f + .22f * v)) : 0.f;
    auto roof = HouseRoof{rise, end}.packed();
    if (inferred) {
        float levels = area < 44.f ? 1.f : 2.f;
        if (english) {
            if (area > 48.f)
                levels = 2.f + std::round(site.urban * (1.f + .82f * u));
        } else if (japanese) {
            if (area >= 31.f)
                levels = 2.f + (v < .09f + .27f * site.urban);
        } else if (tile) {
            levels = std::max(levels, std::round((height - .8f) / 3.26f));
        } else if (american) {
            if (!newEngland && area > 92.f && v < .47f)
                levels = 1.f;
            else if (area > 112.f && v < .34f && newEngland)
                levels = 3.f;
        } else if (area > 160.f && v < .27f) {
            levels = 3.f;
        }
        float storey = english ? 3.08f : japanese ? 2.83f : tile ? 3.23f : 2.96f;
        height = (.33f + .27f * v) + levels * (storey + .18f * (u - .5f)) + HouseRoof::unpack(roof).rise;
    }
    Roof cover = Slate;
    Sample paint{shell.paint & 0xffffffu, Wall((shell.code >> 4) & 7u)};
    unsigned tint = (pattern >> 28) & 3u;
    if (english) {
        // The buff oolitic stone in Bath, dark gritstone and red brick
        // in Leeds and London stocks have visibly different bond and tone.
        // Ease the mix out at the edge of each district.
        auto near = [&](double lat, double lon, double radius) {
            double x = (at.lon - lon) * .60, y = at.lat - lat;
            return std::clamp(1.15 - (x * x + y * y) / (radius * radius), 0., 1.);
        };
        constexpr Sample stock[]{{0x86533f, Brick}, {0x765c4e, Brick}, {0x977557, Brick}, {0x99815f, Brick}};
        constexpr Sample stone[]{
            {0xc4b293, Limestone}, {0xb7a488, Limestone}, {0xcdb797, Limestone}, {0xb0a18c, Limestone}};
        constexpr Sample mill[]{
            {0x994c39, Brick}, {0x844533, Brick}, {0x856f5c, Limestone}, {0x795c49, Brick}};
        if (v < .93 * near(51.383, -2.359, .057))
            paint = stone[tint];
        else if (v < .86 * near(53.805, -1.557, .105))
            paint = mill[tint];
        else if (v < .72f)
            paint = stock[tint];
        cover = (!narrow && !row && v > .81f) ? Clay : Slate;
    } else if (japanese) {
        constexpr Sample siding[]{
            {0xe7d8bd, Stucco}, {0xb2a092, Siding}, {0x73645a, Siding}, {0xe3dfd7, Stucco}};
        if (v < .74f)
            paint = siding[tint];
        cover = v < .78f ? Ceramic : v < .87f ? Sheet : v < .96f ? Slate : Clay;
    } else if (american) {
        constexpr Sample clapboard[]{
            {0xd6d2c2, Siding}, {0x8b9da4, Siding}, {0xc8b48e, Siding}, {0x9ba99d, Siding}};
        if (newEngland || v < .66f)
            paint = clapboard[tint];
        else if (v < .8f)
            paint = {0x965c47, Brick};
    } else if (tile) {
        cover = Clay;
    } else if (north) {
        cover = city == Continental ? (v < .78f ? Clay : Slate) : v < .45f ? Clay : v < .68f ? Sheet : Slate;
    }
    shell.paint = paint.color | (1u << 24) | (1u << 27) | (uint32_t(english) << 29);
    shell.code = city | (uint32_t(paint.wall) << 4) | (uint32_t(cover) << 7) | roof;
}
} // namespace frog::architecture
