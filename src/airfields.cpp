#include "airfields.hpp"
#include <algorithm>
#include <bit>
#include <fstream>

namespace frog {
namespace {
constexpr double metre = radius * rad;
constexpr unsigned illuminated = 1u<<16, airliner = 1u<<18;
double east(Geo at,Geo reference,double scale) {
    return std::remainder(at.lon-reference.lon,360.)*rad*scale;
}

uint32_t u32(const uint8_t* d) {
    return uint32_t(d[0]) | uint32_t(d[1])<<8 | uint32_t(d[2])<<16 | uint32_t(d[3])<<24;
}
double degree(const uint8_t* d){return std::bit_cast<int32_t>(u32(d))*1.e-7;}
float metres(const uint8_t* d){return std::bit_cast<float>(u32(d));}
float displacement(const uint8_t* d){return .5f*float(unsigned(d[0])|(unsigned(d[1])<<8));}
bool designation(uint32_t flags) {
    unsigned number=flags&63u;
    return number>=1 && number<=36;
}
} // namespace

bool Airfields::load(const std::filesystem::path& path) {
    std::ifstream input(path,std::ios::binary);
    std::array<uint8_t,16> header{};
    if (!input.read(reinterpret_cast<char*>(header.data()),16) || u32(header.data())!=0x31415246u ||
        u32(header.data()+4)!=36)return false;
    uint32_t count=u32(header.data()+8);
    if (!count || count>30000) return false;
    std::vector<uint8_t> body(count*36);
    if(!input.read(reinterpret_cast<char*>(body.data()),std::streamsize(body.size())) ||
       input.peek()!=std::char_traits<char>::eof())return false;
    uint32_t hash=2166136261u;
    for(auto b:body)hash=(hash^b)*16777619u;
    if(hash!=u32(header.data()+12))return false;
    std::vector<Strip> built;
    built.reserve(count);
    for (size_t offset=0;offset<body.size();offset+=36){
        auto p=body.data()+offset;
        double lat=degree(p),lon=degree(p+4),lat2=degree(p+8),lon2=degree(p+12);
        if (std::max(std::abs(lat),std::abs(lat2))>80. || std::max(std::abs(lon),std::abs(lon2))>180.)
            return false;
        float h=metres(p+16),h2=metres(p+20),width=metres(p+24);
        float low=displacement(p+28),high=displacement(p+30);
        uint32_t flags=u32(p+32);
        double dlon=std::remainder(lon2-lon,360.);
        Geo centre{.5*(lat+lat2),std::remainder(lon+.5*dlon,360.),.5*(h+h2)};
        double c=radius*std::cos(centre.lat*rad);
        double dx=dlon*rad*c, dz=(lat-lat2)*metre;
        double length=std::hypot(dx,dz);
        if (!(h>=0 && h<=5400 && h2>=0 && h2<=5400 && length>=399. && length<=6301. &&
              width>=10 && width<=96 && low+high<=.601*length && std::abs(h2-h)<.037*length &&
              flags<0x80000u && designation(flags) && designation(flags>>8)))
            return false;
        built.push_back({centre,{{0,0,float(dx/length),float(dz/length)},
                                 {float(length*.5),width*.5f,float(centre.alt),float((h2-h)/length)},
                                 {low,high,float(c),float(flags)}}});
    }
    std::stable_sort(built.begin(), built.end(),[](auto& a,auto& b){return a.centre.lat<b.centre.lat;});
    records=std::move(built);
    return true;
}

auto Airfields::start(double lat) const {
    return std::lower_bound(records.begin(),records.end(),lat,[](const Strip& a,double b){return a.centre.lat<b;});
}

RunwayTable Airfields::view(Geo eye) const {
    RunwayTable result;
    if (eye.alt>30000. || records.empty()) return result;
    constexpr double reach=30800., cell=4500.;
    std::array<double,runwayCount> order{};
    auto& n=result.control[0];
    for (auto it=start(eye.lat-reach/metre); it!=records.end() && it->centre.lat<=eye.lat+reach/metre;++it) {
        auto strip=it->layout;
        double x=east(it->centre,eye,strip.marking.z);
        double z=(eye.lat-it->centre.lat)*metre;
        double score=x*x+z*z;
        if (score>=reach*reach || (n==runwayCount && score>=order.back()))continue;
        strip.track.x=float(x);
        strip.track.y=float(z);
        if(n<runwayCount)++n;
        unsigned i=n-1;
        while(i>0 && score<order[i-1]){
            result.strips[i]=result.strips[i-1];
            order[i]=order[i-1];
            --i;
        }
        order[i]=score;
        result.strips[i]=strip;
    }
    for(unsigned i=0;i<n;i++){
        auto& strip=result.strips[i];
        // Bins are indexed by latitude/longitude in the eye tangent frame.
        // Keep each runway's own east scale for both CPU and GPU geometry.
        double ratio=radius*std::cos(eye.lat*rad)/strip.marking.z;
        double spanX=(std::abs(strip.track.z)*strip.section.x+175.)*ratio;
        double spanZ=std::abs(strip.track.w)*strip.section.x+175.;
        auto index=[](double v){return std::clamp(int(std::floor(8.+v/cell)),0,15);};
        for(int z=index(strip.track.y-spanZ);z<=index(strip.track.y+spanZ);++z)
            for(int x=index(strip.track.x*ratio-spanX);x<=index(strip.track.x*ratio+spanX);++x)
                result.cells[z*16+x]|=1u<<i;
    }
    return result;
}

// Use the same graded rectangle and narrow embankment as the height
// shader, combining crossing strips at the overlap. Leave distant or
// contradictory terrain samples untouched.
double Airfields::height(Geo at, double distance, double original) const {
    if (distance>=27400. || records.empty()) return original;
    double sum=0.,total=0.,weight=0.;
    constexpr double reach=.030;
    for (auto it=start(at.lat-reach); it!=records.end() && it->centre.lat<=at.lat+reach;++it){
        auto t=it->layout.track,p=it->layout.section;
        double dz=(it->centre.lat-at.lat)*metre;
        if (std::abs(dz)>p.x+115.)continue;
        double dx=east(at,it->centre,it->layout.marking.z);
        double y=dx*t.z+dz*t.w,x=dx*t.w-dz*t.z;
        double edge=std::max(std::abs(x)-p.y,std::abs(y)-p.x);
        if (edge>=88.)continue;
        double target=p.z+p.w*std::clamp(y,-double(p.x),double(p.x));
        double a=(1.-smooth(7.,88.,edge))*(1.-smooth(58.,146.,std::abs(original-target)));
        sum+=target*a*a;
        total+=a*a;
        weight=std::max(weight,a);
    }
    if(total<=.00001)return original;
    return std::lerp(original,sum/total,weight*(1.-smooth(17600.,27400.,distance)));
}

// Replicate the *appearance* of typical lights. Actual fixture positions
// and approach categories are not present in the source data.
uint32_t airfieldLights(const RunwayTable& table,std::span<Float4> output) {
    uint32_t n=0;
    for (uint32_t i=0;i<table.control[0];++i) {
        auto strip=table.strips[i];
        unsigned flags=unsigned(strip.marking.w);
        if (!(flags & illuminated))continue;
        auto put=[&](float x,float y,int kind){
            if(n<output.size())output[n++]={x,y,float(kind),2048.f+float(i)};
        };
        float half=strip.section.x, width=strip.section.y;
        float a=-half+strip.marking.x,b=half-strip.marking.y;
        bool major=(flags&airliner)!=0;
        int intervals=std::max(1,int(std::ceil(half/30.f)));
        for(int j=0;j<=intervals;j++) {
            float t=half*(2.f*float(j)/float(intervals)-1.f);
            for(int side:{-1,1}) put((width+1.f)*float(side),t,0);
        }
        if(major) {
            int centres=std::max(1,int(std::round((b-a)/15.f)));
            for(int j=1;j<centres;j++)
                put(0,a+(b-a)*float(j)/float(centres),1+(j%2));
        }
        for(int k:{-1,1}){
            float dir=float(k);
            float threshold=k<0?a:b;
            for(int j=-5;j<=5;++j)put(float(j)*width*.193f,threshold,k<0?3:4);
            if(!major)continue;
            for(int j=1;j<=std::min(10,int((b-a)/120.f));++j)
                for(int side:{-1,1})for(float x:{9.f,11.5f})
                    put(x*float(side),threshold-60.f*float(j)*dir,5);
            for(int j=1;j<=14;++j){
                float t=threshold+dir*30.f*float(j);
                put(0,t,k<0?6:7);
                if(j==10)for(int cell:{-4,-3,-2,-1,1,2,3,4})
                    put(float(cell)*3.5f,t,k<0?6:7);
            }
        }
    }
    return n;
}
} // namespace frog
