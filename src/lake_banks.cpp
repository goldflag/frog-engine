#include "lake_banks.hpp"
#include "central_park.hpp"
#include "inland_water.hpp"
#include <algorithm>

namespace frog {
namespace {
constexpr int n=vectorGroundSide;
constexpr unsigned edgeLimit=6144;
uint32_t randomBits(uint32_t x){
    x=(x^(x>>16))*0x7feb352dU;
    x=(x^(x>>15))*0x846ca68bU;
    return x^(x>>16);
}
float rand01(uint32_t x){return (randomBits(x)>>8)*(1.f/16777216.f);}
} // namespace

void prepareLakeBanks(VectorTile& t){
    if(t.lakes.empty())return;
    // March the contour seen by lakeEdge(). Emit only into vegetated
    // margins. Paved fountains, pools and wharves need clean stone edges.
    float spacing=float(t.span/n);
    uint32_t salt=uint32_t(t.key.x)*506113u ^ uint32_t(t.key.y)*356927u;
    for(int y=0;y<n-1;y++)for(int x=0;x<n-1;x++){
        int i=y*n+x;
        const auto& b=t.basins;
        if(!b[i] || ((b[i]&7)<5))continue;
        int corner[]={i,i+1,i+n+1,i+n};
        int dry=0,wet=0;
        int mask[4];
        for(int k=0;k<4;k++){
            mask[k]=int(t.ground[4*corner[k]+1])-106;
            if(mask[k]>mask[wet])wet=k;
            if(mask[k]<mask[dry])dry=k;
        }
        if(mask[dry]>=0 || mask[wet]<0)continue;
        uint8_t id=b[corner[wet]]>>3;
        if(!id || t.lakes[id-1].area<60)continue;
        int index=4*corner[dry];
        if(t.ground[index]>57 || t.ground[index+2]<109 || t.ground[index+3]<110 ||
           t.channels[corner[wet]]>32)continue;
        // Start with the water-to-land crossing when walking the square
        // clockwise. A saddle produces two independent pieces.
        constexpr float u[]={0,1,1,0},v[]={0,0,1,1};
        auto intersection=[&](int k){
            int j=(k+1)&3;
            float f=float(mask[k])/float(mask[k]-mask[j]);
            return Point{spacing*(x+.5f-n*.5f+std::lerp(u[k],u[j],f)),
                         spacing*(y+.5f-n*.5f+std::lerp(v[k],v[j],f))};
        };
        for(int k=0;k<4;k++){
            if(mask[k]<0 || mask[(k+1)&3]>=0)continue;
            int j=(k+1)&3;
            while(mask[(j+1)&3]<0)j=(j+1)&3;
            auto a=intersection(k),c=intersection(j);
            if(std::hypot(a.x-c.x,a.z-c.z)<.085f)continue;
            if(centralParkMasonry(tileLocation(t,{(a.x+c.x)*.5f,(a.z+c.z)*.5f})))continue;
            t.lakeEdges.push_back({a,c,randomBits(salt^uint32_t(i*4+k)),id,t.ground[index+2]});
            if(t.lakeEdges.size()>=edgeLimit)return;
        }
    }
}

uint32_t sampleLakeBanks(std::span<const CityEntry> entries,const CityMap& map,const Frame& f,bool vegetation,
                         std::span<BankCluster> output){
    if(!map.reflection.y || output.empty())return 0;
    unsigned count=0;
    for(unsigned i=0;i<std::min(entries.size(),size_t(citySlots));i++){
        auto chart=map.transform[i];
        if(!map.lakes[i][0] || chart.w<.45f)continue;
        const auto& t=*entries[i].tile;
        float ex=(f.site.x-chart.x)/chart.z,ez=f.site.y-chart.y;
        if(std::max(std::abs(ex),std::abs(ez))>t.span*.5+300)continue;
        for(const auto& e:t.lakeEdges){
            float h=map.lakes[i][e.id];
            if(h==noLake)continue;
            float x=e.a.x-ex,z=e.a.z-ez,y=h-f.eye.y;
            float d2=x*x+y*y+z*z;
            if(d2>286.f*286.f)continue;
            float dist=std::sqrt(d2);
            float dx=e.b.x-e.a.x,dz=e.b.z-e.a.z;
            float len=std::hypot(dx,dz);
            dx/=len;dz/=len;
            // Vary stretches of exposed rock, shrubs and dense reed
            // beds over tens of metres, independent of camera position.
            float reach=.5f+.23f*std::sin(e.a.x*.16f+e.a.z*.09f)+.28f*std::cos(e.a.z*.29f-e.a.x*.051f);
            float growth=std::clamp(.71f*reach+.29f*rand01(e.seed+1),0.f,1.f);
            float cover=float(smooth(.31f,.77f,e.cover/255.f));
            unsigned groups=unsigned(len*2.43f+rand01(e.seed+5));
            for(unsigned k=0;k<groups;k++){
                uint32_t seed=randomBits(e.seed+k*137u);
                float rank=rand01(seed+1);
                float pick=rand01(seed+2);
                float height=.15f+.46f*rank;
                float width=.24f+.54f*rand01(seed+7);
                float inset=rand01(seed+8)-.34f;
                float kind=0;
                // On a vegetated lake margin, tussocks occupy the wet
                // edge and the taller, woody layer starts just inland.
                if(vegetation && (.14f+.86f*growth)*cover>pick*.80f){
                    if(e.cover>188 && rand01(seed+13)<.32f+.24f*growth){
                        kind=2;
                        height=.88f+1.31f*rank+.60f*growth;
                        width=.74f+.41f*growth+.69f*rand01(seed+7);
                        inset+=.79f+1.27f*rand01(seed+33);
                    }else{
                        kind=1;
                        height=(.47f+.52f*rank)*(.74f+.88f*growth);
                        width=.43f+.47f*rand01(seed+7);
                        inset+=.36f*(growth-.44f)+.50f*rand01(seed+21);
                    }
                }else{
                    if(pick>.87f || rand01(seed+11)>.80f*cover)continue;
                    float mass=.36f+.87f*(1.f-growth)+.77f*std::max(.0f,2.f*rand01(seed+31)-1.f);
                    width*=mass;
                    height=std::min(.91f*width,height*mass);
                    inset=1.24f*inset-.03f;
                }
                float size=std::min(1.f,.0021f*(height+.37f)*f.viewport.y/std::max(.06f,f.upTan.w));
                float far=std::min(276.f,(35.f+167.f*height+38.f*pick)*size);
                float fade=chart.w*float(1.-smooth(.72*far,far,dist));
                if(fade<.015f)continue;
                float s=len*(k+.12f+.76f*rand01(seed+12))/groups;
                // In chart coordinates (south down), the left-hand
                // normal of the segment points towards dry land.
                float px=e.a.x+s*dx+inset*dz,pz=e.a.z+s*dz-inset*dx;
                output[count++]={{chart.x+px*chart.z,h,chart.y+pz,rand01(seed)},
                         {dx,dz,width*std::sqrt(fade),height*fade},
                         {kind,rank,rand01(seed+3),growth}};
                if(count==output.size())return count;
            }
        }
    }
    return count;
}
} // namespace frog
