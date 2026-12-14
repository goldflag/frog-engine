#ifndef FROG_BAY_FERRY_SITE
#define FROG_BAY_FERRY_SITE

// Metres along the waterfront and inland, relative to the Ferry Building
// clock in landmarks.cpp. See tools/bay_streets.md for survey references.
const vec2 sfQuay = vec2(.59130965, .80644460);
const vec2 sfInland = vec2(-.80644460, .59130965);
vec2 sfFerryChart(vec2 p) {
    vec2 d = p - vec2(3461.7002, -271.60473);
    return vec2(dot(d, sfQuay), dot(d, sfInland));
}

// Positive inside the beds. The inset walk and the planting cutouts come
// from the landcover polygons on either side of the foot of Market.
float sfFerryBed(vec2 q) {
    float u = q.x, v = q.y;
    vec2 d = q - vec2(74.35, 112.24);
    vec2 g = vec2(dot(d, vec2(.9888, -.1495)), dot(d, vec2(.1495, .9888)));
    float lawn = min(22.35 - abs(g.x), 7.72 - abs(g.y));
    float east = min(lawn, max(abs(g.x + 3.73) - 14.1, abs(g.y) - 3.71));
    float first =
        min(min(u + 35., -14.3 - u), min(v - 100.45 - .114 * (u + 35.), 107.28 - .114 * (u + 14.) - v));
    float corner =
        min(min(u + 84., -37.8 - u), min(v - 91.8 - .19 * (u + 84.), 106.6 + .122 * (u + 67.9) - v));
    corner = min(corner, 1.03 * (u + 67.9) - 1.4 * (v - 106.6));
    float west = min(max(first, corner), length(q - vec2(-35.3, 114.1)) - 8.47);
    return max(east, west);
}

// The outer perimeter feathers into the survey, independently of the road.
float sfFerryCoverage(vec2 q) {
    float u = q.x, v = q.y;
    if (abs(u) > 170. || v < 1. || v > 170.)
        return 0.;
    float apron = min(min(v - 2.4, 99.2 - .00177 * u * u - v), min(u + 168., 150. - u));
    float lane = u - .155 * v;
    float market = min(min(v - 63., 142.2 - .155 * u - v), min(lane + 23., 109. - lane));
    float join = min(min(u + 86., -u + 9.), min(v - 76., 119. - v));
    float park = min(min(v - 110.8 - clamp(-u - 69.5, 0., 27.) * 1.18, 164. - v), min(u + 112., 3. - u));
    return smoothstep(-1.2, 1.5, max(max(apron, join), max(market, park)));
}
#endif
