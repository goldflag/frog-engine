#ifndef FROG_AIR_MODEL
#define FROG_AIR_MODEL

// Model in km, linear RGB radiance in units of incident solar irradiance
// divided by pi. The same constants drive both the tables and visible rays.
const float groundRadius = 6371.;
const float skyCeiling = 96.;
const vec2 invScale = vec2(1. / 8., 1. / 1.25);
const vec3 rayleigh = vec3(.005802,.013558,.0331);
const vec3 ozone = vec3(.000650,.001881,.000085);
const float clearAerosol = .0064;
const float humidAerosol = .035;
const float albedoMie = .91;
const vec3 solarSpectrum = vec3(1.,.993,.969);
float ozoneDensity(float h) {
    return max(0.,1.-abs(h-25.)/15.);
}
float horizonCosine(float h) {
    return -sqrt(max(0.,h*(2.*groundRadius+h))) / (groundRadius+h);
}
// Spend more texels near the ground and in the rapidly changing twilight
// band. The sun table follows the horizon as it dips below the camera.
vec2 airCoordinates(float h,float mu,int layer,vec2 size) {
    h=clamp(h,0.,skyCeiling);
    if (layer==0) {
        float tangent=horizonCosine(h);
        mu=sqrt(clamp((mu-tangent)/(1.-tangent),0.,1.));
    } else {
        mu=(clamp(sign(mu)*sqrt(abs(mu)),-.56,1.)+.56)/1.56;
        size*=.5;
    }
    vec2 uv=(vec2(mu,sqrt(h/skyCeiling))*(size-1.)+.5)/size;
    return layer==0 ? uv : .5*uv;
}
vec2 angleFromCoordinates(vec2 pixel,vec2 size,int layer) {
    vec2 p=pixel / (size-1.);
    float h=p.y*p.y*skyCeiling;
    float a=p.x*1.56-.56;
    float mu=layer==0 ? mix(horizonCosine(h),1.,p.x*p.x) : a*abs(a);
    return vec2(h,mu);
}
float refracted(float h,float mu) {
    return mu+.0083*exp(-.119*max(0.,h))*(1.-smoothstep(.0,.17,abs(mu)));
}
float dayDisk(float height,float mu) {
    return smoothstep(-.00465,.00465,mu-horizonCosine(height));
}
vec2 airPhase(float cosine) {
    float mu=clamp(cosine,-1.,1.);
    // Rayleigh and Cornette-Shanks phase functions, multiplied by pi.
    const float g=.79;
    float r=.1875*(1.+mu*mu);
    float d=max(.00001,1.+g*(g-2.*mu));
    return vec2(r,2.*r*(1.-g*g)/((2.+g*g)*d*sqrt(d)));
}
#endif
