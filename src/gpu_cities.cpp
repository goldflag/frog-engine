#include "gpu_internal.hpp"
#include "lake_banks.hpp"
#include "inland_water.hpp"

namespace frog {
namespace {
constexpr size_t groundBytes = vectorGroundSide*vectorGroundSide*4;
constexpr size_t surfaceBytes=groundBytes+maxStreetLines*sizeof(StreetLine);
static_assert(surfaceBytes == 393216*4);
constexpr size_t channelPixels = vectorGroundSide * vectorGroundSide;
constexpr size_t channelBytes = 2*channelPixels;
constexpr size_t stagingBytes = groundBytes + channelBytes + surfaceBytes + maxVectorBuildings*sizeof(Building)+maxVectorPoints*sizeof(Point)+
                             maxVectorIndices*sizeof(uint32_t)+maxVectorTrees*sizeof(Crown);
static_assert(citySlots==32 && maxVectorBuildings==16384 && maxVectorPoints==98304 &&
              maxVectorIndices==245760 && maxVectorTrees==32768 && vectorGroundSide==512);
}
void Gpu::Impl::prepareCities() {
    static_assert(maxSights==128 && allCitySlots==80 && skylineSlots==48 && distantLimit==2048);
    if(cities) {
        std::vector<LandmarkVertex> vertices;
        std::vector<uint32_t> indices;
        std::vector<Float4> lamps;
        for(const auto& p:cityLandmarks()){
            auto mesh=makeLandmark(p);
            uint32_t start=uint32_t(vertices.size());
            float r=0;
            for(auto& v:mesh.vertices)
                r=std::max(r,float(std::hypot(v.x,v.y-p.at.alt*.5,v.z)));
            sights.push_back({{0,float(p.at.alt*.5),0,r+5.f},uint32_t(indices.size()),uint32_t(mesh.indices.size())});
            // The signed one-based slot keeps the location in the same
            // uniform table as its parent mesh, including on chart changes.
            for (const auto& lamp:mesh.lights) {
                auto v=lamp.point;
                float id=float(sights.size()) + (lamp.wheel ? 256.f : 0.f);
                lamps.push_back({float(v.x),float(v.y),float(v.z),lamp.red ? -id : id});
            }
            vertices.insert(vertices.end(),mesh.vertices.begin(),mesh.vertices.end());
            for(auto i:mesh.indices)indices.push_back(start+i);
        }
        sightLampCount=uint32_t(lamps.size());
        if (sightLampCount)
            sightLamps=staticBuffer(lamps.data(),lamps.size()*sizeof(Float4),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        sightVertices=staticBuffer(vertices.data(),vertices.size()*sizeof(LandmarkVertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        sightIndices=staticBuffer(indices.data(),indices.size()*sizeof(uint32_t),VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        std::printf("World landmarks: %zu meshes, %zu triangles\n",sights.size(),indices.size()/3);
    }
    // A real array view is required even on a globe-only run. The inactive
    // descriptor uses two texels, and the shader returns before sampling it.
    auto side = cities ? vectorGroundSide : 1u;
    auto usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    textures[32]=image(side,side,VK_FORMAT_R8G8B8A8_UNORM,usage,cities?cityMips:1,cities?citySlots:2);
    // Mip-filter the connected channels separately. Averaging a water
    // category byte first would reclassify ponds beside wooded banks.
    textures[52] = image(side, side, VK_FORMAT_R8G8_UNORM, usage, cities ? cityMips : 1, cities ? citySlots : 2);
    textures[54] = image(side, side, VK_FORMAT_R8G8_UNORM, usage, cities ? cityMips : 1, cities ? nightSlots : 2);
    // Fragment reads are centimetre-accurate from the ground, but never
    // needed on distant pages. A single bind covers all resident streets.
    size_t bytes=cities ? surfaceBytes*citySlots:16;
    auto words = bayStreets.words();
    ensure(bytes+words.size_bytes() <= properties.limits.maxStorageBufferRange,
           "City surface exceeds device limits");
    citySurface = staticBuffer(words.data(),words.size_bytes(),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,bytes);
    for (auto& slot : slots) {
        slot.cityMap=buffer(sizeof(CityMap),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        if (cities || hasCity)
            slot.facadeInstances = buffer(sizeof(FacadePart) * maxFacadeDetails, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        if (moving && (cities || bayStreets.size()))
            slot.pedestrianInstances=buffer(sizeof(Pedestrian)*maxPedestrians,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        if(cities){
            slot.cityStaging=buffer(stagingBytes,VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
            slot.nightInstances = buffer(sizeof(Float4) * (maxNightLights + maxAirfieldLights), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
            slot.quayInstances = buffer(sizeof(Quay) * maxQuays + sizeof(Float4) * maxQuayLights,
                                        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
            slot.bankInstances=buffer(sizeof(BankCluster)*maxBankClusters,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
            slot.deckInstances=buffer(sizeof(Deck)*maxBridgeSpans*citySlots,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        }
    }
}

void Gpu::Impl::locateCities(Frame& frame) {
    cityMap={};
    cityMap.geometry[1]=uint32_t(bayStreets.words().size());
    cityMap.geometry[2]=table.firstStreetTree;
    cityMap.geometry[3]=table.firstStreetTree + table.streetTreeCount;
    cityGroups=surveyGroups=distantGroups=0;
    // Preserve the high-density canopy surveys and their chart coordinates
    // when streamed roads and buildings happen to overlap the same valley.
    unsigned chart=unsigned(frame.site.w);
    bool survey=(chart==2 || chart==3) && frame.surfaceOrigin.w>=0.f && table.region[chart].trees &&
                std::max(std::abs(frame.site.x),std::abs(frame.site.y))<11100.f;
    if(!cities || !cities->map(frame,cityMap))return;
    cityMap.offsets=cityBase;
    streamed={};
    auto& range=streamed.region[4];
    range.firstTree=cityBase[3];
    // Give every bin a disjoint compact list, sized from the actual resident
    // page histograms. The sparse source indices remain stable through uploads.
    auto& batches=streamed.draws;
    uint32_t highest=0,totalTrees=0;
    for(uint32_t i=0;i<citySlots;++i){
        auto& tile=cityMap.counts[i];
        uint32_t n=tile[2];
        if(survey || !forests || frame.surfaceOrigin.w<0.)tile[3]=0;
        uint32_t trees=tile[3];
        if(n){
            highest=i*maxVectorBuildings+n;
            const auto& counts=cities->entries()[i].count;
            for(uint32_t k=1;k<passBatches;k++)batches[k].capacity+=counts[k];
            batches[0].capacity+=n;
            range.buildings+=n;
        }
        if(trees){
            range.crowns=i*maxVectorTrees+trees;
            totalTrees+=trees;
        }
        cityGroups=std::max(cityGroups, (n+63u)/64u+(trees+63u)/64u);
    }
    uint32_t boxRange=highest;
    for(unsigned i=citySlots;i<allCitySlots;++i){
        uint32_t n=cityMap.counts[i][2];
        if(!n)continue;
        range.buildings+=n;
        batches[0].capacity+=n;
        boxRange=citySlots*maxVectorBuildings+(i-citySlots)*distantLimit+n;
        distantGroups=std::max(distantGroups,(n+63u)/64u);
    }
    if(survey){
        const auto& r=table.region[chart];
        range.first=r.first+r.buildings;
        range.firstTree=r.firstTree;
        range.crowns=r.crowns;
        surveyGroups=range.trees=r.trees;
    } else range.trees=totalTrees;
    for(unsigned k=farTree;k<=14;k++)batches[k].capacity=survey?table.draws[k].capacity:totalTrees;
    for(uint32_t i=0;i<batches.size();i++){
        uint32_t bin=i%passBatches;
        auto& batch=batches[i];
        if(i>=passBatches && bin && bin!=13 && bin!=14)batch.capacity=batches[bin].capacity;
        if(survey && i==farTree+passBatches)batch.capacity=table.draws[i].capacity;
        batch.firstVertex=i<<14;
        batch.vertices=table.draws[i].vertices;
        batch.start=streamed.capacity;
        batch.mask=streamed.maskWords;
        bool trees=bin>=farTree && bin<=14;
        if(batch.capacity)batch.words=((trees?range.crowns:bin==0?boxRange:highest)+31u)/32u;
        streamed.capacity+=batch.capacity;
        streamed.maskWords+=batch.words;
    }
    cityMap.geometry[0] = streamed.maskWords + range.crowns;
}

void Gpu::Impl::buildDecks(Slot& slot,const Frame& f) {
    slot.decks=slot.quays=slot.quayLamps=slot.bankCount=0;
    if(f.site.w!=4. || f.eye.y>14500.f)return;
    auto* blocks = static_cast<Quay*>(slot.quayInstances.map);
    slot.quays = cities->waterfront().sample(cities->entries(), cityMap, f, {blocks, maxQuays});
    if (slot.quays && f.sun.y < .025f) {
        auto* lights = reinterpret_cast<Float4*>(blocks + maxQuays);
        slot.quayLamps = quayLights({blocks, slot.quays}, cityMap.water.x, {lights, maxQuayLights});
    }
    if (cityMap.reflection.y>0 && f.eye.y-cityMap.reflection.x<282.f) {
        auto* instances=static_cast<BankCluster*>(slot.bankInstances.map);
        slot.bankCount=sampleLakeBanks(cities->entries(),cityMap,f,forests,{instances,maxBankClusters});
    }
    auto* out=static_cast<Deck*>(slot.deckInstances.map);
    for(size_t i=0;i<citySlots;++i){
        auto tr=cityMap.transform[i];
        if(tr.w<.15f)continue;
        const auto& tile=*cities->entries()[i].tile;
        ensure(tile.bridges.size()<=maxBridgeSpans,"Bridge deck limit exceeded");
        for(auto& span:tile.bridges){
            Point a=span.begin,b=span.end;
            Point m{(a.x+b.x)*.5f,(a.z+b.z)*.5f};
            float len=std::hypot(a.x-b.x,a.z-b.z);
            float dist=std::hypot(tr.x+m.x*tr.z-f.site.x,tr.y+m.z-f.site.y);
            if(len<.35f || dist>8000.f || span.width*f.viewport.y<dist*.33f)continue;
            auto level=[&](Point p){
                return float(surfaceData.surface(tileLocation(tile,p),dist));
            };
            // The elevation source can include the old bridge. Disregard
            // small positive returns on tidal crossings and use the lower
            // of the two flanks on inland waterways.
            float water=level(m);
            int x = std::clamp(int((m.x / tile.span + .5) * vectorGroundSide), 0, int(vectorGroundSide) - 1);
            int y = std::clamp(int((m.z / tile.span + .5) * vectorGroundSide), 0, int(vectorGroundSide) - 1);
            auto sample=y*vectorGroundSide+x;
            unsigned pond=tile.basins.empty()?0:tile.basins[sample]>>3;
            if(pond && cityMap.lakes[i][0] && cityMap.lakes[i][pond]!=noLake)
                water=cityMap.lakes[i][pond];
            else if (cityMap.water.y > 0 && tile.channels[sample] > 32)
                water = cityMap.water.x;
            else if(water>2.f){
                float k=(.55f*span.width+12.f)/len;
                Point n{(a.z-b.z)*k,(b.x-a.x)*k};
                water=std::min({water,level({m.x+n.x,m.z+n.z}),level({m.x-n.x,m.z-n.z})});
            }
            if(water<2.f)water=0.f;
            float high=water+span.clearance;
            auto ramp=[&](Point p,uint32_t mask){
                return (span.flags&mask)!=0?std::clamp(level(p)+.18f,water,high+2.5f):high;
            };
            float lo=ramp(a,8),hi=ramp(b,16);
            auto run=[&](float ground){
                return std::min(len*.39f,std::abs(ground-high)*6.f);
            };
            out[slot.decks++]={{tr.x+a.x*tr.z,tr.y+a.z,tr.x+b.x*tr.z,tr.y+b.z},
                  {high,lo,hi,span.width},{run(lo),run(hi),float(span.flags),water}};
        }
    }
}

void Gpu::Impl::streamCities(Slot& slot) {
    std::memcpy(slot.cityMap.map,&cityMap,sizeof(CityMap));
    if (cities) {
        auto table = cities->lightTable();
        auto* target = static_cast<uint8_t*>(slot.pages.map) + sizeof(PageTable);
        std::memcpy(target, table.data(), sizeof(table));
    }
    auto job = cities ? cities->upload() : std::optional<CityUpload>{};
    auto cmd=slot.cmd;
    constexpr auto readOnly=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    constexpr auto write=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    constexpr auto read=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    constexpr auto transfer=VK_PIPELINE_STAGE_TRANSFER_BIT;
    if(!cityReady) {
        for (unsigned index : {32u, 52u, 54u})
            barrier(cmd, textures[index], VK_IMAGE_LAYOUT_UNDEFINED, readOnly, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                    shaderStages, 0, VK_ACCESS_SHADER_READ_BIT, 0, textures[index].mips);
        cityReady=true;
    }
    if(!job)return;
    auto& tile=*job->tile;
    uint32_t i=job->index;
    auto uploadMask = [&](Image& image, VkDeviceSize offset) {
        auto layout=[&](uint32_t first,uint32_t count, VkImageLayout before,VkImageLayout after,
                        VkPipelineStageFlags src,VkPipelineStageFlags dst,VkAccessFlags from,VkAccessFlags to){
            VkImageMemoryBarrier m{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            m.srcAccessMask=from;m.dstAccessMask=to;m.oldLayout=before;m.newLayout=after;
            m.srcQueueFamilyIndex=m.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
            m.image=image.image;
            m.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,first,count,i,1};
            vkCmdPipelineBarrier(cmd,src,dst,0,0,nullptr,0,nullptr,1,&m);
        };
        layout(0,image.mips,readOnly,write,shaderStages,transfer,VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_TRANSFER_WRITE_BIT);
        VkBufferImageCopy upload{};
        upload.bufferOffset = offset;
        upload.imageExtent={vectorGroundSide,vectorGroundSide,1};
        upload.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,i,1};
        vkCmdCopyBufferToImage(cmd,slot.cityStaging.buffer,image.image,write,1,&upload);
        for(uint32_t m=1;m<image.mips;m++){
            layout(m-1,1,write,read,transfer,transfer,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT);
            int side=vectorGroundSide>>m;
            VkImageBlit blit{};
            blit.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,m-1,i,1};
            blit.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,m,i,1};
            blit.srcOffsets[1]={side*2,side*2,1};blit.dstOffsets[1]={side,side,1};
            vkCmdBlitImage(cmd,image.image,read,image.image,write,1,&blit,VK_FILTER_LINEAR);
        }
        layout(0,image.mips-1,read,readOnly,transfer,shaderStages,VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_SHADER_READ_BIT);
        layout(image.mips-1,1,write,readOnly,transfer,shaderStages,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT);
    };
    if (nightLayer(tile.key.z)) {
        ensure(i >= allCitySlots && i < allCitySlots + nightSlots && tile.ground.size() == lightBytes,
               "Night lighting page exceeds GPU slot");
        i -= allCitySlots;
        std::memcpy(slot.cityStaging.map, tile.ground.data(), lightBytes);
        uploadMask(textures[54], 0);
        return;
    }
    const bool distant=i>=citySlots;
    if(distant)
        ensure(i<allCitySlots && tile.key.z==int(skylineZoom) && tile.buildings.size()<=distantLimit,
               "Distant page exceeds GPU slot");
    else
        ensure(tile.surface.size()==groundBytes/sizeof(uint32_t) && tile.streets.size()<=maxStreetLines &&
               tile.streetPaint.size()>=tile.streets.size()*4 && tile.streetPaint.size()<=maxStreetLines*4 &&
               tile.ground.size()==groundBytes && tile.channels.size()==channelPixels &&
               (tile.basins.empty() || tile.basins.size()==channelPixels) && tile.buildings.size()<=maxVectorBuildings &&
               tile.points.size()<=maxVectorPoints && tile.triangles.size()<=maxVectorIndices && tile.trees.size()<=maxVectorTrees,
               "Vector page exceeds GPU slot");
    auto* ptr=static_cast<uint8_t*>(slot.cityStaging.map);
    if (!distant) {
        std::memcpy(ptr,tile.ground.data(),groundBytes);
        auto* mask=ptr+groundBytes;
        for(size_t k=0;k<channelPixels;k++){
            mask[2*k]=tile.channels[k];
            mask[2*k+1]=tile.basins.empty()?0:tile.basins[k];
        }
    }
    size_t cursor = groundBytes + channelBytes;
    auto depend=[&](auto src,auto dst,VkAccessFlags from,VkAccessFlags to){
        VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        m.srcAccessMask=from;m.dstAccessMask=to;
        vkCmdPipelineBarrier(cmd,src,dst,0,1,&m,0,nullptr,0,nullptr);
    };
    // The last frame may still read a recycled page. Synchronise before
    // overwriting the slot, without a host wait or a device-idle operation.
    depend(shaderStages,transfer,VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_TRANSFER_WRITE_BIT);
    auto copy=[&](unsigned source, const auto& values, size_t stride) {
        if(values.empty())return;
        size_t bytes=values.size()*sizeof(values[0]);
        auto start=distant?citySlots*maxVectorBuildings+(i-citySlots)*distantLimit:size_t(i)*stride;
        auto dst=(cityBase[source]+start)*sizeof(values[0]);
        if(values.data()!=reinterpret_cast<const void*>(ptr+cursor))std::memcpy(ptr+cursor,values.data(),bytes);
        VkBufferCopy region{cursor,dst,bytes};
        vkCmdCopyBuffer(cmd,slot.cityStaging.buffer,sources[source+1].buffer,1,&region);
        cursor+=bytes;
    };
    copy(0,tile.buildings,maxVectorBuildings);
    if(distant){
        depend(transfer,shaderStages,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT);
        return;
    }
    size_t lines=tile.streetPaint.size()*sizeof(uint32_t);
    std::memcpy(ptr+cursor,tile.surface.data(),groundBytes);
    if(lines) std::memcpy(ptr+cursor+groundBytes,tile.streetPaint.data(),lines);
    VkBufferCopy block{cursor,bayStreets.words().size_bytes()+i*surfaceBytes,groundBytes+lines};
    vkCmdCopyBuffer(cmd,slot.cityStaging.buffer,citySurface.buffer,1,&block);
    cursor+=block.size;
    copy(1,tile.points,maxVectorPoints);
    copy(2,tile.triangles,maxVectorIndices);
    std::span<Crown> crowns(reinterpret_cast<Crown*>(ptr+cursor),tile.trees.size());
    for(size_t k=0;k<crowns.size();k++){
        auto& t=tile.trees[k];
        auto quant=[](float x){return uint32_t(std::clamp(std::lround(x*16)+32768,0l,65535l));};
        crowns[k]={quant(t.center.x)|(quant(t.center.z)<<16),t.traits};
    }
    copy(3,crowns,maxVectorTrees);
    depend(transfer,shaderStages,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT);

    uploadMask(textures[32], 0);
    uploadMask(textures[52], groundBytes);
}
} // namespace frog
