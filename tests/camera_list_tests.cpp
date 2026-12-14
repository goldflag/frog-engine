#include "camera_list.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace frog;
int main() {
    const std::string header="lat_deg,lon_deg,height_m,reference,yaw_deg,pitch_deg,vfov_deg,hour,world_s,weather\r\n";
    const std::string valid="40.71635,-74.02765,3.5,agl,104,4,36,15.1,17.41,overcast";
    std::istringstream poses(header+valid+"\r\n\r\n-12,179.99,7500,msl,253,-42,35,22,44,storm");
    auto rows=readCameras(poses);
    if (rows.size()!=2 || rows[0].groundHeight!=3.5 || rows[0].camera.yaw!=104*rad ||
        rows[0].weather!=Weather::Overcast || rows[1].groundHeight || rows[1].camera.pitch!=-42*rad ||
        rows[1].weather!=Weather::Storm || rows[1].seconds!=44 || rows[0].camera.fov!=36.*rad)
        throw std::runtime_error("camera fields");
    std::string names=header.substr(0,header.size()-2);
    std::istringstream windy(names+",date,wind_from_deg,wind_mps\n"+valid+",2025-05-29,90,6.75");
    auto shot=readCameras(windy).front();
    if (!shot.track || !shot.wind || shot.wind->east!=-6.75f || std::abs(shot.wind->south)>1.e-6f)
        throw std::runtime_error("east wind must travel west");
    std::istringstream south(names+",wind_from_deg,wind_mps\n"+valid+",180,12");
    auto southerly=readCameras(south).front();
    if (!southerly.wind || southerly.wind->south!=-12.f)
        throw std::runtime_error("undated wind columns");
    Frame test{};
    applyWeather(test, Weather::Rain, 8.);
    test.advection.x=12.f;
    shot.wind->apply(test);
    if (test.wind.x!=-6.75f || test.wind.z<=0.f || test.wind.w!=8.f || test.advection.x!=0.f)
        throw std::runtime_error("rain, clock and phase under fixed wind");
    for(auto suffix:{",0,-1",",361,2",",nan,5",",0,130",",0,"}){
        std::istringstream bad(names+",wind_from_deg,wind_mps\n"+valid+suffix);
        try {
            readCameras(bad);
        } catch(const std::runtime_error&) {
            continue;
        }
        throw std::runtime_error("accepted malformed wind");
    }
    for(auto line:{"","0,0,0,agl,0,0,50,14,1,clear","nan,0,3,msl,0,0,50,12,1,fair",
                 "0,0,30,msl,0,0,50,14,1,unknown","1,91,4,msl,0,0,9,11,1,fog,extra",
                 "1,91,,msl,0,0,9,11,1,fog","1,91,3,msl,0,0,9,11,1,fog,"}) {
        std::istringstream bad(header+line);
        bool failed=false;
        try {
            readCameras(bad);
        } catch(const std::runtime_error&) {
            failed=true;
        }
        if(!failed) throw std::runtime_error("accepted malformed camera");
    }
    std::cout<<"Camera list coordinates, profiles and malformed input passed\n";
}
