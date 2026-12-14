#ifndef FROG_ARCHITECTURE
#define FROG_ARCHITECTURE
// Numeric fields shared with regions.hpp. The mirror variant sees only
// the original material kind. No extra interpolators or buffer bindings.
const uint parisCity=1u, britishCity=2u, yorkCity=3u, japanCity=4u, italyCity=5u, bayCity=6u, alpineCity=14u;
const uint medCity=7u, eastAsiaCity = 12u, northAmericaCity=13u;
const uint stoneWall=1u, brickWall=2u, renderWall=3u, concreteWall=4u, sidingWall=5u, metalWall=6u, glassWall=7u;
const uint tarRoof=0u, zincRoof=1u, slateRoof=2u, clayRoof=3u, tileRoof=4u, panelRoof=5u, paleRoof=6u, gravelRoof=7u;
const uint slopeRoof=1u, steppedRoof=2u, mansardRoof=3u;
uint districtOf(uint code) { return code & 15u; }
uint finishOf(uint code) { return (code >> 4u) & 7u; }
uint coverOf(uint code) { return (code >> 7u) & 7u; }
uint sectionOf(uint code) { return (code >> 10u) & 3u; }

// SurveyWall in regions.hpp owns these bits only on flat New York lots.
uint surveyWall(uint code) {
    return sectionOf(code) == 0u && districtOf(code) == yorkCity ? (code >> 12u) & 7u : 0u;
}
float shaftPitch(uint seed) {
    return 1.91 + .228 * (float((seed >> 12u) & 255u) / 255.);
}
float shaftShift(uint phase, float width, float pitch) {
    float shift = (float(phase) - 32.) * .25;
    return width > 18. ? shift - clamp(2. * shift, -pitch, pitch) : 0.;
}
bool wideBay(uint code, uint seed, float height) {
    if ((seed & 2048u) == 0u) return false;
    uint city = districtOf(code), finish = finishOf(code);
    bool narrow = (city == italyCity && finish != concreteWall && finish != metalWall && height < 35.) ||
                  (finish == brickWall && (city == britishCity || city == yorkCity) && height < 31.);
    return !narrow || ((seed >> 4u) & 3u) == 0u;
}

uint describe(uint kind, uint code, uint detail) {
    return mirrorPass ? kind : kind | ((code & 4095u) << 8u) | (detail << 20u);
}
#endif
