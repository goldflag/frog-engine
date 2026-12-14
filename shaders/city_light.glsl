#ifndef FROG_CITY_LIGHT
#define FROG_CITY_LIGHT
// A few adjacent panes share a room. Tenants and whole floors switch
// independently. Integrate the openings once they become subpixel.
vec3 interior(vec2 cell, uint seed, bool home, bool office, bool storefront, float pane, float farAmount) {
    float key = float(seed % 1021u);
    float floorSeed = hash12(vec2(cell.y, key));
    vec2 suite = vec2(floor((cell.x + floorSeed * 2.) / (office ? 4. : 2.)), cell.y);
    float building = hash12(vec2(key, float((seed >> 10) % 829u)));
    float tenant = hash12(suite + vec2(key, 13.));
    float fraction = storefront ? .78 : home ? .28 : .10 + .31 * building;
    if (office)
        fraction *= mix(.225, 1.32, smoothstep(.18, .63, floorSeed));
    float lit = smoothstep(.96, 1.04, tenant + fraction);
    float warm = hash12(suite.yx + vec2(281., key));
    float temp = home ? .80 + .20 * warm : clamp(warm * .83 + .35 * building, 0., 1.);
    vec3 lamp = mix(vec3(.36, .43, .52), vec3(.60, .312, .10), temp);
    float blind = hash12(cell - key);
    float power = (storefront ? 1.1 : .65) * (.37 + .63 * blind);
    vec3 nearLight = lamp * lit * power;
    float block = hash12(floor(cell / vec2(4., 2.)) + key);
    vec3 farLight = mix(vec3(.164, .17, .18), vec3(.23, .132, .060), home ? .89 : building);
    farLight *= fraction * (.15 + 1.09 * block);
    return pane * mix(nearLight, farLight, farAmount);
}

vec3 floodLight(vec3 p, vec3 n, vec3 paint, uint finish) {
    if (finish == 2u && paint.r > paint.b * 3. && p.y > 12.) {
        // Vermilion tower shafts are lit at the base and just above the road.
        float up = max(0., p.y - 74.);
        float beam = exp(-abs(p.y - 22.) * .041) + smoothstep(65., 82., p.y) * exp(-.011 * up);
        return paint * (.028 + .32 * beam) * (.63 + .37 * abs(n.z));
    }
    if (finish == 3u)
        return vec3(.026, .014, .007);
    return vec3(0.);
}
#endif
