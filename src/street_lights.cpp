#include "street_lights.hpp"
#include "street_life.hpp"
#include "tokyo.hpp"
#include "city_stream.hpp"
#include <algorithm>

namespace frog {
namespace {
enum Kind { Lantern, Head, Tail, Signal, Window, Display };
constexpr float cellSize=6.f;
constexpr int side=StreetLightGrid::side;
float sq(float x) {return x*x;}
} // namespace

void StreetLighting::addModel(const Landmark& mesh, bool motor) {
    auto& model=mounts.emplace_back();
    // Average the corners of each pair of lenses instead of duplicating
    // an emitter at every tessellated face of a lamp.
    struct Group {
        Vec3 sum{};
        unsigned n{};
        uint32_t paint{};
    };
    std::array<Group,8> groups{};
    for (auto& v:mesh.vertices) {
        if(v.material!=5 && v.material!=6 && v.material!=23)continue;
        unsigned k=0;
        if (motor){
            if(v.material==23 || v.y>1.7f || std::abs(v.z)<1.f)continue;
            if (v.material==5 && v.z>0)continue;
            if (v.material==6 && v.z<0)continue;
            k=(v.z>0?4u:2u)+unsigned(v.x>0);
        }else if (v.material==23)k=1;
        else if (v.y<2.5f)continue;
        auto& g=groups[k];
        g.sum=g.sum+Vec3{v.x,v.y,v.z};
        ++g.n;
        g.paint=v.color;
    }
    for(unsigned i=0;i<groups.size();++i){
        auto& g=groups[i];
        if(!g.n)continue;
        auto p=g.sum*(1./g.n);
        int type=i==0?Lantern:i==1?Signal:i<4?Head:Tail;
        Float4 color=type==Head?Float4{.92f,.93f,1.f,.137f}:
                    type==Tail?Float4{1.f,.029f,.012f,.11f}:
                    type==Signal?((g.paint>>16&255)>136?Float4{1.f,.046f,.012f,.138f}:Float4{.008f,1.f,.34f,.138f}):
                    Float4{1.f,.67f,.36f,.34f};
        model.push_back({float(p.x),float(p.y),float(p.z),type,color});
    }
}

void StreetLighting::sample(StreetLightGrid& out,const Frame& f,const CityMap& city,Terrain terrain,
                            std::span<const Vehicle> positions,std::span<const FacadePart> details) {
    out.bounds={};
    if((f.site.w!=4.f && f.site.w!=1.f) || f.eye.y > 2500 || f.world.w!=0.f)
        return;
    const float rain=f.stream.w*std::max(f.wind.z,f.advection.z);
    const float night=float(1.-smooth(-.095,.084,f.sun.y));
    if(night<.01f && rain<.01f)return;
    const float west=std::floor(f.site.x/cellSize)*cellSize-cellSize*side*.5f;
    const float north=std::floor(f.site.y/cellSize)*cellSize-cellSize*side*.5f;
    unsigned count=0;
    auto place=[&](float x,float y,float z,float radius,float strength,Float4 color,Float4 beam){
        if(count>=out.lamps.size() || strength<=.003f)return;
        float range=sq(x-f.site.x)+sq(z-f.site.y)+sq(y-f.eye.y);
        if(range>98.f*98.f)return;
        float power=strength*float(1.-smooth(65.*65.,98.*98.,range));
        if(power<=.003f)return;
        if(!count){
            out.cells={};
            ranks={};
            out.bounds={west,north,1.f/cellSize,1.f};
        }
        auto id=++count;
        out.lamps[id-1]={{x,y,z,radius},{color.x*power,color.y*power,color.z*power,color.w},beam};
        float gx=(x-west)/cellSize,gz=(z-north)/cellSize;
        float spread=radius/cellSize;
        for(int j=std::max(0,int(gz-spread));j<=std::min(side-1,int(gz+spread));++j){
            for(int i=std::max(0,int(gx-spread));i<=std::min(side-1,int(gx+spread));++i){
                float dx=(i+.5f-gx)*cellSize,dz=(j+.5f-gz)*cellSize;
                float d=sq(dx)+sq(dz), facing=dx*beam.x+dz*beam.y;
                if(d>sq(radius+.71f*cellSize))continue;
                if(beam.z==Head && facing<-4.3f)continue;
                float rank=power/(3.f+d);
                if(beam.z==Head && facing<.8f*std::sqrt(d))rank*=.16f;
                size_t cell=size_t(j*side+i);
                auto& scores=ranks[cell];
                auto& ids=out.cells[cell];
                // Preserve contiguity so a zero index terminates the GPU walk.
                size_t k=0;
                while(k<scores.size() && scores[k]>=rank)++k;
                if(k==scores.size())continue;
                for(size_t n=scores.size()-1;n>k;--n) {
                    scores[n]=scores[n-1];
                    ids[n]=ids[n-1];
                }
                scores[k]=rank; ids[k]=id;
            }
        }
    };
    for(auto& v:positions){
        if((v.color & parkedCar) || v.model>=mounts.size() || mounts[v.model].empty())continue;
        if(sq(v.x-f.site.x)+sq(v.z-f.site.y)>107.f*107.f)continue;
        float c=std::cos(v.yaw),s=std::sin(v.yaw);
        // Transform the mounts with the same bank, grade and heading as
        // vehicle.vert, keeping the lamps attached on a steep cross-slope.
        float cr=std::cos(v.roll), sr=std::sin(v.roll);
        float cp=std::cos(v.pitch), sp=std::sin(v.pitch);
        for (auto& m:mounts[v.model]) {
            float side=cr*m.x-sr*m.y, up=sr*m.x+cr*m.y;
            float back=sp*up+cp*m.z;
            float x=v.x+c*side-s*back;
            float y=v.y+cp*up-sp*m.z;
            float z=v.z+s*side+c*back;
            float sign=m.type==Tail?-1.f:1.f;
            float reach=m.type==Head?22.f:m.type==Tail?8.f:m.type==Signal?15.f:23.f;
            float intensity=m.type==Head?1.46f:m.type==Tail?.51f:m.type==Signal?.84f:3.05f;
            float activation=m.type==Lantern?night:std::max(night,.76f*rain);
            place(x,y,z,reach,intensity*activation,m.color,{sign*s,-sign*c,float(m.type),0});
        }
    }
    const auto g=geographic(f.camera);
    if(f.site.w==4.f && std::abs(g.lat-35.6595)<.002 && std::abs(g.lon-139.7005)<.003) {
        for(const auto& board:tokyoDisplays()) {
            auto t=city.landmarks[board.landmark];
            if(t.w<=0)continue;
            float x=t.x+float(board.point.x)*t.w,z=t.z+float(board.point.z);
            if(board.lantern) {
                place(x,t.y+float(board.point.y),z,45.f,board.power*night,
                      {.94f,.89f,.86f,board.width},{0,0,float(Lantern),0});
                continue;
            }
            float reach=28.f+board.width*4.38f;
            place(x,t.y+float(board.point.y),z,reach,board.power*(night+.28f*rain),
                  {1.f,.64f,.37f,board.width},
                  {float(board.face.x),float(board.face.z),float(Display),board.palette});
            if(board.point.y<6.5) {
                // Shopfront downlights and reflected spill on the pavement.
                place(x+float(board.face.x)*2.1f,t.y+4.f,z+float(board.face.z)*2.1f,
                      24.f,4.15f*night,{1.f,.846f,.71f,1.31f},{0,0,float(Lantern),0});
            }
        }
    }
    for(auto& d:details){
        if(count>=out.lamps.size())break;
        if(d.kind!=19 && d.kind!=20)continue;
        // Baked facades already carry chart coordinates and a height
        // above sea level. Their IDs aren't indices into the page table.
        float x=d.center.x, y=d.center.y, z=d.center.z;
        if (f.site.w == 4.f) {
            const auto& tr=city.transform[d.building/maxVectorBuildings];
            x=tr.x+x*tr.z;
            z+=tr.y;
        }
        if(sq(x-f.site.x)+sq(z-f.site.y)>98.f*98.f)continue;
        bool display=d.kind==19 && (d.seed&0x40000000u)!=0;
        if (f.site.w == 4.f) {
            double lat=g.lat-(z-f.site.y)/(radius*rad);
            double lon=g.lon+(x-f.site.x)/(f.site.z*rad);
            y+=float(terrain.surface({lat,lon,0}));
        }
        float width=std::clamp(d.axes.z,.55f,8.f);
        float palette=float((d.seed*0x9e3779b9u)>>29);
        float intensity=display?(.57f+2.8f*night):night*(d.kind==19?.76f:1.17f);
        place(x,y,z,display?34.f:13.f,intensity,{1.f,.64f,.37f,width},
              {d.axes.y,-d.axes.x,float(display?Display:Window),palette});
    }
}
} // namespace frog
