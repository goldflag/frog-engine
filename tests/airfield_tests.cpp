#include "airfields.hpp"
#include "tile_fixture.hpp"
#include <bit>

namespace {
using namespace test_tiles;

void pack(){
    Scratch root;
    auto source=root.path/"test.bin";
    Bytes body;
    auto word=[&](uint32_t value){
        for(int k=0;k<4;k++)body.push_back(uint8_t(value>>(8*k)));
    };
    for (int32_t i:{0,1799900000,0,-1799900000})word(uint32_t(i));
    for (float v:{10.f,18.f,48.f})word(std::bit_cast<uint32_t>(v));
    word(120u+65536u*40u);
    word(9u+(27u<<8)+(1u<<16)+(1u<<18));
    uint32_t hash=2166136261u;
    for(auto b:body) hash=(hash^b)*16777619u;
    auto strip=body;
    body={'F','R','A','1'};
    word(36);word(1);word(hash);
    body.insert(body.end(),strip.begin(),strip.end());
    write(source,body);
    Airfields fields;
    require(fields.load(source) && fields.size()==1,"decode simple airfield");
    auto west=fields.view({0,-180,240});
    auto east=fields.view({0,180,240});
    auto s=west.strips[0];
    require(east.control[0]==1 && west.cells==east.cells && west.cells[8*16+8]==1,
            "one runway across date line");
    require(std::abs(s.track.x)<.01 && std::abs(s.track.z-1.f)<.0001f && std::abs(s.track.w)<.0001f &&
            std::abs(s.section.x-1111.949)<.01 && s.marking.x==60 && s.marking.y==20,
            "geodetic width, length and longitudinal offsets");
    require(std::abs(fields.height({0,-180,0},0,0)-14.)<.001 &&
            std::abs(fields.height({0,179.990,0},0,0)-10.)<.001 &&
            std::abs(fields.height({0,-179.990,0},0,0)-18.)<.001,
            "measured profile at both ends and midpoint");
    require(fields.height({.004,180,0},0,29)==29 && fields.height({0,-180,0},0,870)==870 &&
            fields.height({0,-180,0},33000,21)==21 && !fields.view({0,180,44000}).control[0],
            "limit embankment and reject gross altitude mismatches");
    std::array<Float4,1200> lamps{};
    unsigned count=airfieldLights(west,lamps);
    require(count>275 && count<lamps.size(),"bounded light set");
    std::array<unsigned,8> roles{};
    for(auto l:std::span(lamps).first(count)){
        require(l.w==2048.f && l.z>=0 && l.z<=7 && std::abs(l.x)<=25 && std::abs(l.y)<=1532,
                "lamp belongs to its strip");
        ++roles[unsigned(l.z)];
    }
    require(roles[3]==11 && roles[4]==11 && roles[6]==22 && roles[7]==22 &&
            roles[1]>=roles[2] && roles[1]-roles[2]<=1,"paired threshold, approach, and centreline rows");
    require(airfieldLights(west,std::span(lamps).first(1))==1,"respect lamp destination");
    west.strips[0].marking.w=0;
    require(!airfieldLights(west,lamps),"unlit strip");
    body.back()^=2;
    write(source,body);
    require(!fields.load(source) && fields.size()==1,"rejected damaged directory atomically");
}

void sample(const std::filesystem::path& source){
    if(!fs::is_regular_file(source))return;
    Airfields f;
    require(f.load(source),"installed airfield data");
    auto sfo=f.view({37.613538,-122.35716,33});
    bool found=false;
    for(unsigned i=0;i<sfo.control[0];i++){
        auto strip=sfo.strips[i];
        unsigned code=(unsigned(strip.marking.w)>>8)&255u;
        if(code!=28u+3u*64u)continue;
        auto t=strip.track;
        double x=t.x+strip.section.x*t.z,z=t.y+strip.section.x*t.w;
        if(std::hypot(x,z)>.05)continue;
        found=strip.section.y>30.f && strip.marking.y>91.f && strip.marking.y<92.f;
    }
    require(found,"San Francisco 28R coordinates, width and displacement");
    auto hnd=f.view({35.55,139.79,272});
    require(hnd.control[0]>=4 && hnd.control[0]<=runwayCount,"Haneda");
    std::vector<Float4> bulbs(maxAirfieldLights);
    require(airfieldLights(hnd,bulbs)>1500,"airfield lights");
    require(std::abs(f.height({35.524003,139.803464,0},0,0)-46.*.3048)<.01,
            "Haneda offshore deck");
    std::printf("Checked %zu runway records\n",f.size());
}
}
int main(int argc,char** argv){
    try{
        pack();
        if(argc>1)sample(std::filesystem::path(argv[1])/"runways.bin");
        std::puts("Airfield geometry, lighting, elevation, wrap and corruption checks passed");
    }catch(const std::exception& e){
        std::fprintf(stderr,"%s\n",e.what());
        return 1;
    }
}
