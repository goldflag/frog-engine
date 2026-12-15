#include "weather.hpp"
#include "relief.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace frog;
namespace {
void require(bool test, const char* name) {
    if (!test)
        throw std::runtime_error(name);
}
void checkPresets() {
    constexpr std::array names{"clear", "fair", "broken", "overcast", "rain", "storm", "fog", "snow",
                               "cumulus", "front", "showers"};
    static_assert(names.size() == size_t(Weather::Count));
    Frame frame{};
    frame.stream.w = 0.f;
    frame.sun.w = .75f;
    for (size_t i = 0; i < names.size(); ++i) {
        Weather which = Weather(i);
        require(weatherName(which) == names[i], "weather selection");
        applyWeather(frame, which, 155.125);
        Float4 layer = frame.weather, wind = frame.wind;
        require(layer.x >= 0 && layer.x <= 1 && layer.y > 0 && layer.z > 0 && layer.w >= 0,
                "physical cloud dimensions");
        require(wind.z >= 0 && wind.z <= 1 && wind.w == 155.125f, "deterministic time");
        require((wind.z > 0) == (which == Weather::Rain || which == Weather::Storm || which == Weather::Showers), "wet atmosphere");
        if (frame.scud.x > 0.f)
            require(frame.scud.y > 0.f && frame.scud.z > 0.f && frame.scud.y + frame.scud.z <= layer.y &&
                        frame.scud.w > 0.f, "low fragments below deck");
        require((frame.advection.z>0)==(which==Weather::Snow),"snowfall preset");
        require((frame.advection.w>0)==(which==Weather::Storm),"electrical storm preset");
        require(frame.stream.w == 0 && frame.sun.w == .75f, "preserve switches and exposure");
        applyWeather(frame, which, 0);
        require(frame.wind.w == 0 && frame.wind.x == wind.x && frame.weather.y == layer.y, "weather seek");
        if (which == Weather::Clear)
            require(layer.x == 0 && layer.w == 0, "clear visibility");
    }
}
void checkCloudHistory() {
    auto cam = tour(1,0.);
    auto first = frameOf(cam,1025,639,12.,16.,1.f,0);
    first.stream.w = 1.f;
    applyWeather(first, Weather::Broken,12.);
    auto second = first;
    applyWeather(second, Weather::Broken,12.0625);
    reproject(second,first,1);
    require(second.cloudHistory.w > .99f, "retain advancing clouds");
    require(std::abs(second.cloudHistory.x+.75f) < 1e-5f &&
            std::abs(second.cloudHistory.z+.25f) < 1e-5f, "undo cloud travel");
    // With the eye moving with the cloud, the parcel's position in the
    // local frame should be stationary, even across a wind-speed change.
    auto same = second;
    same.camera = first.camera + tangent(geographic(first.camera)).world({.75,0.,.25});
    same.advection.x = (second.wind.x - 3.f) * second.wind.w;
    same.wind.x = 3.f;
    reproject(same,first,2);
    require(std::abs(same.cloudHistory.x)+std::abs(same.cloudHistory.z) < 1e-4f,
            "paired cloud and camera motion");
    auto passing = first;
    passing.eye.y = 3850.f;
    auto fast = passing;
    fast.camera = passing.camera + tangent(geographic(passing.camera)).world({75.,0.,0.});
    reproject(fast,passing,2);
    require(fast.cloudHistory.w == 0.f && std::abs(fast.cloudHistory.x - 75.f) < .001f,
            "refresh a fast crossing but retain the cloud motion vector");
    fast.eye.y = passing.eye.y = 52000.f;
    reproject(fast,passing,2);
    require(fast.cloudHistory.w > .99f, "reuse distant clouds at the same speed");
    auto disabled = first;
    disabled.stream.w = 0.f;
    reproject(second,disabled,3);
    require(second.cloudHistory.w == 0.f, "no history from skipped compute pass");
    applyWeather(second, Weather::Storm,12.0625);
    reproject(second,first,4);
    require(second.cloudHistory.w == 0.f, "different cloud base invalidates history");
    auto storm = second;
    storm.lightning.w = .91f;
    reproject(storm,second,5);
    require(storm.cloudHistory.w == 0.f, "flash lights current clouds immediately");
    reproject(second,storm,6);
    require(second.cloudHistory.w == 0.f, "no residual glow when lightning is disabled");
    auto fog = first;
    fog.weather.w += .65f;
    reproject(fog,first,7);
    require(fog.cloudHistory.w == 0.f, "visibility jump invalidates cloud lighting");
    applyWeather(fog, Weather::Fog, 12.);
    require(!fog.hasCloudDeck(), "marine inversion replaces the upper deck");
    auto mixed = fog;
    mixed.weather.x += .05f;
    require(mixed.hasCloudDeck(), "a partial inversion retains the upper deck");
    reproject(mixed,fog,7);
    require(mixed.cloudHistory.w == 0.f, "no cloud reconstruction from fog scratch layers");
    auto rising = first;
    rising.eye.y = 32000.f;
    auto higher = rising;
    higher.eye.y += 32.f;
    reproject(higher,rising,8);
    require(higher.cloudHistory.w > .99f, "clouds persist on climb through the stratosphere");
    auto orbit = higher;
    orbit.eye.y = skyCeilingMetres;
    reproject(orbit,higher,9);
    require(orbit.cloudHistory.w == 0.f, "skip local march above atmosphere");
    reproject(higher,orbit,10);
    require(higher.cloudHistory.w == 0.f, "do not read stale cloud history on reentry");
    reproject(first,second,0);
    require(first.cloudHistory.w == 0.f, "independent still resets sky");
}
void checkLightning() {
    Frame f{};
    f.camera=position(45.47,9.18,187.);
    f.eye.y=187;
    f.stream.w=1;
    applyWeather(f,Weather::Storm,4.);
    stormLight(f,4.);
    auto event=f.lightning;
    require(event.w>.95f && event.y>f.weather.y && event.y<f.weather.y+f.weather.z,"strike in cloud");
    std::array<LightningSegment,maxLightningSegments> path;
    auto count = lightningPath(f,path);
    require(count > 256 && count < path.size(),"bounded branching path");
    auto coincides = [](Float4 a, Float4 b){ return a.x == b.x && a.y == b.y && a.z == b.z; };
    require(coincides(path[0].start,event) && path[255].end.y < 0., "cloud-to-ground endpoints");
    for (unsigned i=1; i<count; ++i) {
        const auto& start = path[i].start;
        bool connected = coincides(path[i-1].end,start);
        for (unsigned j=0; !connected && j<i; ++j)
            connected = coincides(path[j].start,start);
        require(connected && start.w > 0.f && start.w <= 1.f,"fork anchored on an existing channel");
    }
    auto centers=f.flashCenters;
    require(centers.front().y<centers.back().y && centers.front().w > 0.f, "diffuse sources on stroke");
    require(lightningPath(f,std::span(path).first(19))==19,"honour shorter upload");
    stormLight(f,6.);
    require(f.lightning.w==0 && lightningPath(f,path)==0,"bounded pulse");
    stormLight(f,4.);
    require(f.lightning.x==event.x && f.lightning.z==event.z && f.lightning.w==event.w,"repeatable strike");
    require(lightningPath(f,path)==count && coincides(centers.back(),f.flashCenters.back()), "repeatable forks");
    f.stream.w=0;
    stormLight(f,4.);
    require(f.lightning.w==0,"storm disabled");
}
void checkTerrainGrain() {
    auto data = rockRelief();
    require(data.size()==4*reliefSide*reliefSide, "grain stride");
    double total=0, square=0, close=0, far=0;
    for(int i=0; i<reliefSide*reliefSide; ++i) {
        int v=data[i*4];
        total+=v;
        square+=v*v;
        int row=i/reliefSide*reliefSide;
        close+=std::abs(v-data[4*(row+(i+1)%reliefSide)]);
        far+=std::abs(v-data[4*(row+(i+57)%reliefSide)]);
    }
    double n=reliefSide*reliefSide, average=total/n;
    double deviation=std::sqrt(square/n-average*average);
    require(average>105 && average<155 && deviation>20 && deviation<80, "terrain grain contrast");
    require(close<far*.65 && close>far*.05,"coherent terrain grain");
}
} // namespace
int main() {
    checkPresets();
    checkCloudHistory();
    checkLightning();
    checkTerrainGrain();
    std::cout << "Weather profiles, repeatable clock and terrain grain passed\n";
}
