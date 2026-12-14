#ifndef FROG_SIGN_COLORS
#define FROG_SIGN_COLORS
// Shared with src/shop_signs.hpp. The lamp grid uses the same colors as
// the signs, so a changing programme spills its own hue onto the street.
layout(set = 0, binding = 50, std140) uniform ShopSigns {
    uvec4 words[48];
    uvec4 names[4];
    uvec4 strokes[32];
    uvec4 california[4];
    vec4 colors[8];
    uvec4 displays[6];
} shop;

vec3 signColor(uint family) {
    return shop.colors[family & 7u].rgb;
}
#endif
