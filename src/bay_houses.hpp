#pragma once

#include "regions.hpp"

namespace frog::bay {
// The matching confidence is resolved offline. These coarse classes do
// not identify particular styles, cladding, roof shapes or individual lots.
struct Residence {
    uint8_t record{};

    unsigned era() const { return record & 7u; }
    bool timber() const { return record & 8u; }
    unsigned storeys() const { return (record >> 4u) & 7u; }
    bool apartments() const { return record & 128u; }
    bool valid() const { return era() >= 1 && era() <= 6 && storeys() <= 5; }

    float height(float source, uint32_t flags) const {
        // Never replace measured elevations or a supplied floor count.
        // The assessor count often excludes a low garage or basement.
        if (!valid() || (flags & 129u) != 1u || !storeys() || storeys() > 4)
            return source;
        float pitch = era() <= 2 ? 3.39f : 2.96f;
        float plinth = storeys() >= 3 || apartments() ? .78f : 2.47f;
        return std::min(16.7f, plinth + pitch * float(storeys()));
    }

    uint32_t paint(uint32_t seed) const {
        // Historic redwood houses, stucco over wood in the expansion
        // west, small postwar houses, then newer render and fibre cement.
        constexpr uint32_t historic[]{0xa6b5b0, 0x9ba7ac, 0xd2b997, 0xe9ddca, 0xa0a58f, 0xc1b08d, 0xb38d7d,
                                      0xb8b9aa, 0xcebbb2, 0x778d94, 0x8c8f84, 0xe5d2a4, 0xc7c1b1, 0xadabb8};
        constexpr uint32_t stucco[]{0xe9e2d7, 0xe1d5c3, 0xe5d4ae, 0xd2cabc, 0xe9d8c0, 0xd9b59a, 0xc2b5ab,
                                    0xbbbfb3, 0xd8c7bf, 0xe4e2d8, 0xe2dbc9, 0xcac5bc, 0xd2d4ce, 0xc6c5c1};
        constexpr uint32_t postwar[]{0xb5c4bd, 0xf1e8d7, 0xccc5b9, 0xd4bab1, 0xe3d7c1, 0xc5beb4, 0xd5c5a5,
                                     0xa4b8c1, 0xc7cec8, 0xc2d1d1, 0xb8b3ac, 0xece3d1, 0xd6d5d4, 0xe8c990};
        constexpr uint32_t modern[]{0xb6b9b6, 0xe2ded8, 0x919695, 0xd7d8d3, 0xc3bdb7, 0x817f7a, 0xe1d6c9,
                                    0xc8c4bc, 0xdddbd0, 0xafac9f, 0x9caaab, 0xedece2, 0xb0a494, 0x9b9e99};
        auto i = (seed >> 12u) % std::size(historic);
        return era() <= 2 ? historic[i] : era() == 3 ? stucco[i] : era() == 4 ? postwar[i] : modern[i];
    }

    // Supply the same wall and roof material numbers used by the paged
    // renderer. The existing pitched bit controls both picking and draws.
    uint32_t describe(uint32_t seed, uint32_t flags, uint32_t color, unsigned n, float halfLength,
                      float halfWidth, float height, uint32_t& surface) const {
        using namespace architecture;
        if (!valid())
            return 0;
        constexpr unsigned trim[]{0, 96, 82, 14, 5, 3, 6};
        constexpr unsigned pitch[]{0, 36, 16, 8, 4, 5, 7};
        bool wood = timber() && (seed >> 6u) % 100 < trim[era()];
        bool slot = n >= 4 && n <= 20 && halfWidth >= 2.21f && halfWidth < 5.56f &&
                    halfLength > 1.24f * halfWidth && height - .42f * halfWidth > 4.69f;
        bool gable =
            !(flags & 256u) && slot &&
            ((flags & 16u) || ((seed >> 16u) % 100 < (apartments() ? pitch[era()] / 2 : pitch[era()])));
        Wall finish = wood ? Siding : Stucco;
        Roof cover = gable              ? (era() == 3 && (seed & 7u) < 3 ? Clay : Slate)
                     : (seed & 7u) < 3  ? Pale
                     : (seed & 7u) == 7 ? Membrane
                                        : Gravel;
        // Leave explicit colours intact. The remaining variation is
        // tied to the same source identity as the pattern of windows.
        if (!color)
            surface = (surface & 0xff000000u) | paint(seed);
        surface = (surface & ~(1u << 27)) | (uint32_t(gable) << 27);
        return uint32_t(California) | (uint32_t(finish) << 4) | (uint32_t(cover) << 7);
    }
};
} // namespace frog::bay
