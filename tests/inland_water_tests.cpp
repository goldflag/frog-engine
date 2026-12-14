#include "inland_water.hpp"
#include "lake_banks.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace frog;
namespace {
constexpr int n=vectorGroundSide;
void check(bool ok,const char* error){
    if(!ok)throw std::runtime_error(error);
}
struct Dem:HeightLayer{
    int zoom=14;
    mutable int reads{};
    int zoomAt(Geo)const override{return zoom;}
    mutable unsigned pixels=0;
    std::optional<Pixel> waterSample(Geo at) const override {
        if((++pixels)%7==0)return Pixel{238,231,220};
        return at.lat>0 ? Pixel{33,65,51} : Pixel{22,52,40};
    }
    double sample(Geo at,double,double)const override{
        ++reads;
        return at.lon>0?65.:at.lat>0?36.:at.lat<-.009?45.:17.;
    }
};
VectorTile& page(CityEntry& e,int x,int y=0){
    e.key={int(cityZoom),8191+x,8192+y};
    e.tile=std::make_unique<VectorTile>();
    auto& t=*e.tile;
    t.key=e.key;
    t.span=2000.;
    t.origin={-y*2000/(rad*radius),(x-.5)*2000/(rad*radius),0.};
    t.ground.resize(n*n*4);
    t.channels.resize(n*n);
    t.basins.resize(n*n);
    return t;
}
void fill(VectorTile& t,int x,int y,int w,int h){
    for(int j=y;j<y+h;j++)for(int i=x;i<x+w;i++){
        int px=j*n+i;
        t.basins[px]=1;
        t.ground[4*px+1]=255;
    }
}
}
int main(){
    std::array<CityEntry,4> entries{};
    auto& a=page(entries[0],0);
    auto& b=page(entries[1],1);
    auto& c=page(entries[2],0,1);
    for(int i=0;i<n*n;++i){
        a.ground[i*4+2]=199;
        a.ground[i*4+3]=128;
    }
    for(int x=21;x<211;++x){
        a.basins[155*n+x]=streamBed;
        a.ground[4*(155*n+x)+1]=127;
    }
    a.channels[155*n+26]=64;
    fill(a,390,410,122,102);
    fill(a,15,50,100,46);
    fill(a,170,55,1,1);
    fill(b,0,391,12,75);
    fill(c,450,0,12,28);
    fill(c,70,80,22,36);
    for(int i=80;i<116;i++)c.channels[i*n+82]=255;
    for(auto& e:entries)if(e.tile)prepareLakes(*e.tile);
    check(a.lakes.size()==2 && b.lakes.size()==1 && c.lakes.size()==3,"components or channel exclusion");
    check(!a.basins[55*n+170] && !c.basins[83*n+82],"island or channel mistaken for pond");
    check((a.basins[n*411+401]&7)==7 && (a.basins[n*409+401]&7)==6,"broken lip");
    Dem dem;
    Terrain terrain{};
    terrain.pages=&dem;
    WaterTable levels{};
    LakeColors colors{};
    resolveLakes(entries,terrain,levels,&colors);
    check(colors[0][1]==colors[1][1] && colors[0][1]==colors[2][c.basins[451]>>3],
          "connected lake changed color across a page boundary");
    check((colors[0][1]&0xffffff)==0x283416 && (colors[0][2]&0xffffff)==0x334121 &&
          (colors[0][1]>>24)>(colors[0][2]>>24),"lake scale or median daylight color");
    check(dem.pixels<=44,"lake color should reuse the dominant page probes");
    check(levels[0][1]==17 && levels[0][2]==36,"two distinct water levels");
    check(levels[1][1]==17 && levels[2][c.basins[451]>>3]==17,"unjoined horizontal or vertical seam");
    check(!levels[3][0] && dem.reads<=44,"probes leaked onto empty page");
    CityMap atlas{};
    atlas.lakes=levels;
    atlas.transform[0].w=1;
    atlas.water.x=2;
    Frame view{};
    view.camera=position(-.006,-.001,30.);
    view.forwardTime={0,-1,0,0};
    view.eye.y=30;
    auto low=reflectionPlane(entries,atlas,view);
    check(low.y==1 && low.x==17,"wrong reflection plane");
    check(!a.lakeEdges.empty() && b.lakeEdges.empty(),"shoreline cover rule");
    atlas.reflection=low;
    atlas.transform[0].z=1;
    view.site={630,614,6371000,4};
    view.viewport.y=1080;
    view.upTan.w=.43;
    std::array<BankCluster,1024> clusters{};
    auto length=sampleLakeBanks(entries,atlas,view,true,clusters);
    check(length>35 && length<=clusters.size(),"missing or excessive details");
    bool shrubs=false, reeds=false;
    for(unsigned j=0;j<length;j++){
        auto& c=clusters[j];
        check(c.anchor.y==17 && c.span.z>0 && c.span.w>0 && std::isfinite(c.anchor.x),"bank footing");
        check(std::abs(std::hypot(c.span.x,c.span.y)-1)<1.e-5,"edge orientation");
        shrubs|=c.style.x==2;
        reeds|=c.style.x==1;
    }
    check(shrubs && reeds,"missing vegetation");
    check(sampleLakeBanks(entries,atlas,view,true,std::span(clusters).first(7))==7,"output limit");
    length=sampleLakeBanks(entries,atlas,view,false,clusters);
    check(length>10 && std::all_of(clusters.begin(),clusters.begin()+length,
                [](auto c){return c.style.x==0;}),"tree toggle");
    view.eye.y=2750;
    check(reflectionPlane(entries,atlas,view).x==2,"unnecessary high-altitude reflection");
    auto ground=[&](double x,double y){return lakeGround(a,levels[0],(x+.5)/n,(y+.5)/n,53.);};
    check(a.basins[155*n+27]==streamBed && !a.basins[155*n+26] && ground(27,155)==53,
          "a hillside stream became a flat lake or overwrote a river");
    check(ground(495.3,426.5)==17 && ground(511.9,511.9)==17,"not flat");
    check(std::abs(ground(395,409.5)-17.04)<1e-5,"shore not interpolated");
    check(ground(411,403)==53 && ground(411,407)>ground(411,408),"bank gradient");
    dem.zoom=9;
    resolveLakes(entries,terrain,levels,&colors);
    check(!colors[0][1],"stale color remained after imagery eviction");
    check(!levels[0][0] && ground(495,426)==53,"overview pixel used as precise elevation");
    auto& d=page(entries[3],0);
    for(int i=0;i<160;i++)fill(d,16*(i%16),16*(i/16),4,4);
    prepareLakes(d);
    check(d.lakes.size()==lakeSlots-1 && (d.basins[16*n+14*16]>>3)==31 && !d.basins[16*n+15*16],"label overflow");
    std::cout<<"Connected lakes, bank filtering and DEM fallback passed\n";
}
