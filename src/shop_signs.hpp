#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace frog {
// Array indices in room_displays.py. One trade occupies the entrance
// display and up to three related arrangements fill adjacent windows.
struct ShopWindow {
    enum Display : uint32_t {
        Wine,
        Books,
        Bakery,
        Flowers,
        Tables,
        Bar,
        Espresso,
        Lounge,
        Dress,
        Clothing,
        Bags,
        Palms,
        Reception,
        Vases,
        Chair,
        Console,
        Ramen,
        Library,
        Cakes,
        Booth,
        Boutique,
        Scents,
        Nursery,
        Produce
    };
    enum Room : uint32_t { Shelves, Dining, Studio, Lobby };
    uint32_t bits;
    constexpr ShopWindow(Room room, Display second, Display third, Display fourth)
        : bits((room << 24) | second | (third << 8) | (fourth << 16)) {}
};
static_assert(sizeof(ShopWindow) == 4);

// Matches the std140 block in sign_colors.glsl. A read-only lookup per
// lit sign avoids materializing a separate dictionary per fragment on
// drivers that put dynamically indexed shader constants on the stack.
struct ShopSigns {
    using enum ShopWindow::Display;
    using enum ShopWindow::Room;
    std::array<std::array<uint32_t, 2>, 96> words{};
    uint32_t names[16] = {
        0xff020100u, // カフェ
        0xff040300u, // カメラ
        0xff070605u, // ホテル
        0xff0a0908u, // サロン
        0x0c0b0400u, // カラオケ
        0x0e0f0e0du, // コーヒー
        0x0a030e04u, // ラーメン
        0xff101312u, // シネマ
        0x0a151614u, // キッチン
        0xff1d1c04u, // ライブ
        0xff03190du, // コスメ
        0xff071c13u, // ネイル
        0xff031f18u, // アニメ
        0xff1d0411u, // クラブ
        0xff1a1600u, // カット
        0x0e12111eu, // タクシー
    };
    // Eight strokes per glyph. Four nibbles define each line segment.
    uint32_t strokes[32][4] = {
        {0xd5cc25d5u, 0xbe9dccbeu, 0x776a7277u, 0x00006a2eu}, // カ
        {0xd3c823d3u, 0x9b3ec89bu, 0u, 0u},                   // フ
        {0x898d59c9u, 0x00004dddu, 0u, 0u},                   // ェ
        {0xa78ab2a7u, 0x5c1e8a5cu, 0x99db3699u, 0u},          // メ
        {0x16d623c3u, 0xba9cd6bau, 0x00009c4eu, 0u},          // ラ
        {0x828e15e5u, 0x472a8e6du, 0xb7dc2a1bu, 0u},          // ホ
        {0x16e633c3u, 0x8a6c868au, 0x00006c3eu, 0u},          // テ
        {0x593c5359u, 0x929d3c1du, 0xcce99dccu, 0u},          // ル
        {0x424915e5u, 0xb89cb2b8u, 0x00009c5eu, 0u},          // サ
        {0x23d3232du, 0x2cdcd3ddu, 0u, 0u},                   // ロ
        {0x2d8b2355u, 0xb9e48bb9u, 0u, 0u},                   // ン
        {0xa2ae15e5u, 0x9569ae8du, 0x0000692bu, 0u},          // オ
        {0x55285255u, 0xa59845e5u, 0x7c4e987cu, 0u},          // ケ
        {0xd3dd23d3u, 0x00002cdcu, 0u, 0u},                   // コ
        {0x000018e8u, 0u, 0u, 0u},                            // ー
        {0x3c5d323cu, 0x38875dddu, 0x000087c5u, 0u},          // ヒ
        {0xe39a13e3u, 0x78bd4778u, 0u, 0u},                   // マ
        {0x55286255u, 0xd5bb55d5u, 0x8d4ebb8du, 0u},          // ク
        {0x16473354u, 0x8bb83d8bu, 0x0000b8e4u, 0u},          // シ
        {0x35d56293u, 0x8a1cd58au, 0x9adc898eu, 0u},          // ネ
        {0x19e825c4u, 0x0000629eu, 0u, 0u},                   // キ
        {0x7434b374u, 0x747a17e7u, 0x6c3e7a6cu, 0u},          // チ
        {0x6779375au, 0xbb8ed7bbu, 0u, 0u},                   // ッ
        {0x3da9333du, 0x0000a9e5u, 0u, 0u},                   // レ
        {0xe2b612e2u, 0x795c7579u, 0x00005c2eu, 0u},          // ア
        {0xc38923c3u, 0x5b1d895bu, 0x000089deu, 0u},          // ス
        {0x56a8525eu, 0x0000a8dau, 0u, 0u},                   // ト
        {0xb2b94249u, 0x9c5eb99cu, 0u, 0u},                   // リ
        {0xa568d2a5u, 0x868e6819u, 0u, 0u},                   // イ
        {0xc59b25c5u, 0x7d3e9b7du, 0xc2e492b4u, 0u},          // ブ
        {0x55287255u, 0xd5ab55d5u, 0x7d4eab7du, 0x0000598bu}, // タ
        {0x1beb35c5u, 0u, 0u, 0u},                            // ニ
    };
    uint32_t california[16] = {0, 11, 79, 3, 80, 81, 15, 9, 7, 82, 83, 84, 10, 85, 86, 87};
    float colors[8][4] = {{.8f, .038f, .02f},    {.01f, .155f, .72f},  {.92f, .48f, .063f},
                          {.018f, .54f, .412f},  {.69f, .052f, .235f}, {.316f, .123f, .62f},
                          {.031f, .518f, .827f}, {.64f, .66f, .756f}};
    ShopWindow displays[ShopWindow::Produce + 1] = {{Shelves, Bar, Vases, Wine},         // Wine
                                                    {Shelves, Library, Lounge, Books},   // Books
                                                    {Dining, Espresso, Cakes, Tables},   // Bakery
                                                    {Studio, Nursery, Palms, Flowers},   // Flowers
                                                    {Dining, Espresso, Booth, Cakes},    // Tables
                                                    {Dining, Booth, Wine, Tables},       // Bar
                                                    {Dining, Tables, Cakes, Booth},      // Espresso
                                                    {Dining, Bar, Chair, Palms},         // Lounge
                                                    {Studio, Clothing, Boutique, Bags},  // Dress
                                                    {Studio, Boutique, Dress, Bags},     // Clothing
                                                    {Studio, Boutique, Scents, Dress},   // Bags
                                                    {Studio, Vases, Flowers, Reception}, // Palms
                                                    {Lobby, Chair, Console, Palms},      // Reception
                                                    {Lobby, Console, Palms, Chair},      // Vases
                                                    {Lobby, Palms, Reception, Console},  // Chair
                                                    {Lobby, Lounge, Palms, Vases},       // Console
                                                    {Dining, Bar, Booth, Ramen},         // Ramen
                                                    {Shelves, Books, Lounge, Library},   // Library
                                                    {Dining, Bakery, Tables, Espresso},  // Cakes
                                                    {Dining, Bar, Tables, Espresso},     // Booth
                                                    {Studio, Bags, Clothing, Dress},     // Boutique
                                                    {Studio, Flowers, Palms, Scents},    // Scents
                                                    {Studio, Flowers, Palms, Nursery},   // Nursery
                                                    {Shelves, Bakery, Wine, Produce}};   // Produce
};
static_assert(sizeof(ShopSigns) == (48 + 4 + 32 + 4 + 8 + 6) * 16);

inline constexpr auto shopSigns = []() consteval {
    ShopSigns table;
    constexpr std::string_view words[]{
        "COFFEE", "ATELIER", "HOTEL",   "BAKERY", "BISTRO", "PAPER",   "STUDIO", "MARKET", "DINER",
        "PIZZA",  "CAFE",    "BOOKS",   "FLORA",  "CLUB",   "BRASS",   "SALON",  "SPARK",  "LIME",
        "NORTH",  "ISLANDS", "BLOOM",   "STEREO", "NIGHT",  "RIVOLI",  "MAISON", "CAFE",   "ATELIER",
        "BISTRO", "LIVRES",  "HOTEL",   "POMME",  "CAVE",   "LUCIEN",  "FLEURS", "MARCHE", "SAVON",
        "LOUISE", "VOYAGES", "COLETTE", "WREN",   "FIELDS", "BAKERY",  "CLOTH",  "HAYES",  "MARKET",
        "HOTEL",  "HEATH",   "CAFE",    "BRASS",  "BOOKS",  "MILLER",  "BELL",   "COFFEE", "KINGS",
        "GROVE",  "FIORI",   "LIBRI",   "BAR",    "CAFFE",  "VINI",    "GELATO", "CASA",   "FORNO",
        "PANE",   "MODA",    "LUCE",    "ROSSI",  "OLIVA",  "CENTRO",  "GRANO",  "PORTA",  "ALPIN",
        "KAFFEE", "HAUS",    "MILCH",   "MARKT",  "KAESE",  "BROT",    "BLUMEN", "WINES",  "RECORDS",
        "SUSHI",  "TACOS",   "FLOWERS", "REPAIR", "DELI",   "NOODLES", "BAGELS", "OPEN",   "MENU",
        "SOUPE",  "QUICHE",  "TARTE",   "VINS",   "PASTA",  "VINO"};
    static_assert(std::size(words) == 96);
    for (unsigned i = 0; i < std::size(words); ++i) {
        auto word = words[i];
        if (word.empty() || word.size() > 7)
            throw "A shop sign needs one to seven characters";
        for (unsigned j = 0; j < 7; ++j) {
            char letter = j < word.size() ? word[j] : ' ';
            table.words[i][j / 4] |= uint32_t(letter) << (8 * (j % 4));
        }
        table.words[i][1] |= uint32_t(word.size()) << 24;
    }
    return table;
}();
} // namespace frog
