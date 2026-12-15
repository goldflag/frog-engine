#ifndef FROG_ORBITAL_CLOUDS
#define FROG_ORBITAL_CLOUDS

// The coarse global composite measures cloud cover, not height. Split
// its optical thickness between a low deck and an ice bank. Correlate
// that split over synoptic distances and retain the regional cover slider.
float orbitalMask(vec3 normal, float mip) {
    float map = textureLod(earthClouds,globalUV(normal),mip).r;
    float bias = frame.metering.w;
    return mix(max(0.,map+min(0.,bias)),1.,.60*max(0.,bias));
}

// Resolve the map below its native footprint with filtered, Earth-fixed
// lobes. The larger ones also supply the slope facing the sunlight.
vec2 orbitalRelief(vec3 p, vec3 sun, float footprint, float high) {
    if (footprint >= 12400.)
        return vec2(0.);
    float gain = 1. - smoothstep(2100.,12400.,footprint);
    p *= 1. / 135168.;
    vec4 cells = vapor(p);
    vec4 ahead = vapor(p + sun*.024);
    float slope = dot(cells.rgb-ahead.rgb,vec3(.41,.45,.14));
    float billow = dot(cells.rgb,vec3(.40,.43,.17))-.487;
    vec3 warp = .235*(cells.arg-.5);
    float puff = cellular(p.zxy*4. + warp) - .527;
    float wisp = cellular(p.yzx*14. - warp) - .527;
    float relief = .74*billow + .67*puff*(1.-smoothstep(660.,3900.,footprint))
                 + .46*wisp*(1.-smoothstep(130.,980.,footprint));
    return gain*(1.-.23*high)*vec2(relief,slope);
}

vec4 orbitalBank(vec3 ray, float limit, float high, float shell, float weight) {
    float r = 1. / frame.world.y;
    float b = -(r + frame.eye.y) * ray.y;
    float c = (frame.eye.y - shell) * (2.*r + frame.eye.y + shell);
    float disc = b*b-c;
    if (b <= 0. || disc <= 0.)
        return vec4(0.);
    float t = c/(b + sqrt(disc));
    if (t >= limit)
        return vec4(0.);
    vec3 normal = normalize(vec3(0.,r+frame.eye.y,0.) + ray*t);
    float facing = max(.018,-dot(ray,normal));
    float footprint = t * 2.*frame.upTan.w/(frame.viewport.y*sqrt(facing));
    float mip = max(0.,log2(max(.01,footprint/9772.)));
    float mask = orbitalMask(normal,mip);
    if (mask < .018)
        return vec4(0.);
    mat3 axes = cloudField().eastUpSouth;
    vec3 point = axes * normal * r;
    float system = vapor(point / 2100000.).r;
    vec2 shape = orbitalRelief(axes*normal*(r+shell),axes*frame.sun.xyz,footprint,high);
    float raw = mask + shape.x*smoothstep(.018,.42,mask);
    float ice = .12 + .68*smoothstep(.31,.96,mask+.57*(system-.50));
    float part = mix(1.-ice,ice,high);
    float tau = -log(max(.002,1.-smoothstep(.059,.90,raw)));
    float opacity = 1.-exp(-tau*part*inversesqrt(.22+.78*facing*facing));
    opacity *= smoothstep(0.,310.,limit-t) * smoothstep(.0,.046,facing);
    if (opacity < .001)
        return vec4(0.);

    float solar = dot(frame.sun.xyz,normal);
    float up = max(.0,solar);
    vec3 light = sunlightAt(shell*.001,solar);
    float slope = clamp(1.38*shape.y,-.25,.19);
    float front = max(0.,dot(ray,frame.sun.xyz));
    // The upper bank passes a little forward-scattered sunlight even
    // while the lower deck is moving into the Earth's shadow.
    float side = (1.-up)*(.11+.21*pow(front,6.))*(.55+.45*high);
    float beam = (.68*up+.29*sqrt(up)+side) * (.79+.19*mask+slope);
    vec3 ambient = skyAt(solar) * vec3(1.14,1.09,1.0);
    vec3 cloud = ambient + light * max(0.,beam);
    // Only integrate air above this bank. Applying the ground column
    // here turns even very high clouds blue near the limb.
    vec2 cosine = sqrt(facing*facing+vec2(.0019,.00029));
    vec2 column = (exp(-shell*.001*invScale)-exp(-frame.eye.y*.001*invScale))/(cosine*invScale);
    vec3 radiance = airAt(cloud,ray,column,shell*.001+3.,solar);
    return vec4(radiance,1.) * (opacity*weight);
}

// Shadow the ground before atmosphere, then place the two premultiplied
// banks over its apparent colour. This path is shared by terrain and
// the analytical globe, including the switchover between them.
vec4 orbitalClouds(inout vec3 ground, vec3 ray, vec3 normal, float limit, bool land) {
    float weight = cloudAmount() * smoothstep(10500.,15600.,frame.eye.y) *
                   (1.-weatherRange()*cloudReach(limit));
    if (weight <= 0.)
        return vec4(0.);
    const float low = 2820., high = 8860.;
    if (land) {
        float solar = dot(frame.sun.xyz,normal);
        float stepM = limit*2.*frame.upTan.w/frame.viewport.y;
        float mip = max(0.,log2(max(.01,stepM/9772.)));
        vec3 shift = frame.sun.xyz * (frame.world.y / max(.083,solar));
        float near = orbitalMask(normal+shift*low,mip);
        float far = orbitalMask(normal+shift*high,mip+.36);
        float shadow = mix(near,far,.36);
        ground *= 1.-weight*smoothstep(-.02,.25,solar)*.45*smoothstep(.10,.83,shadow);
    }
    vec4 upper = orbitalBank(ray,limit,1.,high,weight);
    vec4 lower = orbitalBank(ray,limit,0.,low,weight);
    return upper + lower*(1.-upper.a);
}
#endif
