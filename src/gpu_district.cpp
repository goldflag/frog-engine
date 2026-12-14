#include "gpu_internal.hpp"
#include "coast.hpp"
#include "lake_banks.hpp"

namespace frog {
void Gpu::Impl::prepareDistrict(Terrain terrain, const fs::path& data) {
    hasCity = !terrain.bay.empty();
    surfaceData = terrain;
    // Actors, lamps and bridge ramps follow the same graded shores as
    // terrain vertices. Raw elevation data can include tree canopies.
    if (cities)
        surfaceData.objects = cities;
    atlasIndex = buffer(atlasIndexBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    std::memset(atlasIndex.map, 0, atlasIndexBytes);
    if (!terrain.coast.empty()) {
        ensure(terrain.coast.size() == coastBytes, "Incomplete coastal survey");
        upload(51, terrain.coast.data(), coastBytes, coastSide, coastSide, VK_FORMAT_R8G8B8A8_UNORM);
    } else {
        constexpr uint32_t empty = 0;
        upload(51, &empty, sizeof(empty), 1, 1, VK_FORMAT_R8G8B8A8_UNORM);
    }
    if (!terrain.survey.empty()) {
        ensure(terrain.survey.size() == surveyValues, "Incomplete high-resolution coastal survey");
        upload(52, terrain.survey.data(), terrain.survey.size_bytes(), surveySide, surveySide,
               VK_FORMAT_R16G16B16A16_UNORM);
    } else {
        constexpr uint32_t empty = 0;
        upload(52, &empty, sizeof(empty), 1, 1, VK_FORMAT_R8G8B8A8_UNORM);
    }
    if (hasCity) {
        ensure(compressed && properties.limits.maxImageDimension2D >= 8192,
               "San Francisco requires desktop BC textures. Use --no-city for the global viewer.");
        upload(13, terrain.bay.data(), terrain.bay.size_bytes(), resolution, resolution, VK_FORMAT_R16_UNORM);
        auto blocks = [&](int binding, const char* file, uint32_t width, VkFormat format) {
            auto payload = readFile(data / file, mipBytes(width, width));
            if (binding == 17)
                facadeDetails.setBayRoads(payload);
            upload(binding, payload.data(), payload.size(), width, width, format);
        };
        blocks(14, "bay.photo.bin", 8192, VK_FORMAT_BC7_SRGB_BLOCK);
        blocks(15, "bay.downtown.bin", 8192, VK_FORMAT_BC7_SRGB_BLOCK);
        blocks(16, "bay.ground.bin", 4096, VK_FORMAT_BC7_UNORM_BLOCK);
        blocks(17, "bay.roads.bin", 8192, VK_FORMAT_BC5_UNORM_BLOCK);
        if (fs::exists(data / "bay.detail.bin")) {
            size_t bytes = mipBytes(8192, 8192);
            auto file = readFile(data / "bay.detail.bin", atlasIndexBytes + bytes);
            std::memcpy(atlasIndex.map, file.data(), atlasIndexBytes);
            upload(31, file.data() + atlasIndexBytes, bytes, 8192, 8192, VK_FORMAT_BC7_SRGB_BLOCK);
        }
        auto outline = readFile(data / "bay.skyline.bin", 4096 * 4096 * 2);
        upload(25, outline.data(), outline.size(), 4096, 4096, VK_FORMAT_R16_UNORM);
    }
    if (hasCity || (cities && moving)) {
        std::vector<LandmarkVertex> vertices;
        std::vector<uint32_t> indices;
        auto meshes = hasCity ? landmarks(terrain.bay) : std::vector<Landmark>{};
        if (picker)
            picker->addLandmarks(meshes);
        std::vector<Float4> fixtures;
        for (const auto& mesh : meshes)
            for (auto& lamp : mesh.lights) {
                auto p = lamp.point;
                float code = mesh.name == "Bay Bridge" ? 2.f : 1.f;
                if (lamp.strip > 0)
                    code = 4.f + lamp.strip;
                fixtures.push_back({float(p.x), float(p.y), float(p.z), lamp.red ? -1.f : code});
            }
        lampCount = uint32_t(fixtures.size());
        if(lampCount) lampVertices = staticBuffer(fixtures.data(), fixtures.size() * sizeof(Float4),
                                    VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        size_t staticCount = meshes.size();
        if (moving) {
            if(hasCity) traffic = std::make_unique<Traffic>(meshes);
            for (auto& model : vehicles())
                meshes.push_back(std::move(model));
            firstStreet = uint32_t(meshes.size() - staticCount);
            if (cities || bayStreets.size())
                for (auto& model : streetModels())
                    meshes.push_back(std::move(model));
            firstBoat = uint32_t(meshes.size() - staticCount);
            if(hasCity) for (auto& model : watercraft())
                meshes.push_back(std::move(model));
            firstFerry=uint32_t(meshes.size()-staticCount);
            if(cities) for (auto& model:riverFleet())
                meshes.push_back(std::move(model));
        }
        size_t numPoints = 0, numIndices = 0;
        for (auto& m : meshes) {
            numPoints += m.vertices.size();
            numIndices += m.indices.size();
        }
        vertices.reserve(numPoints);
        indices.reserve(numIndices);
        for (auto& part : meshes) {
            if (part.indices.empty())
                continue;
            uint32_t base = uint32_t(vertices.size());
            uint32_t first = uint32_t(indices.size());
            Vec3 low{1e10, 1e10, 1e10}, high{-1e10, -1e10, -1e10};
            for (auto v : part.vertices) {
                low = {std::min(low.x, double(v.x)), std::min(low.y, double(v.y)),
                       std::min(low.z, double(v.z))};
                high = {std::max(high.x, double(v.x)), std::max(high.y, double(v.y)),
                        std::max(high.z, double(v.z))};
                vertices.push_back(v);
            }
            auto center = (low + high) * .5;
            // Keep wakes and tire contact shadows in the same buffers but out
            // of opaque/shadow draws. Even an untaken discard in the shared
            // surface shader prevents early depth rejection on some GPUs.
            const bool dynamic = monuments.size() >= staticCount;
            std::vector<uint32_t> transparent;
            if (dynamic) {
                if (models.size()<firstBoat)
                    lighting.addModel(part,isStreetVehicle(uint32_t(models.size()),firstStreet));
                for (size_t i = 0; i < part.indices.size(); i += 3) {
                    auto material = part.vertices[part.indices[i]].material;
                    auto& list = (material == 7 || material == 26) ? transparent : indices;
                    for (int k = 0; k < 3; ++k)
                        list.push_back(base + part.indices[i + k]);
                }
            } else {
                for (auto i : part.indices)
                    indices.push_back(base + i);
            }
            auto& records = dynamic ? models : monuments;
            records.push_back(
                {{float(center.x), float(center.y), float(center.z), float(.5 * length(high - low) + 5)},
                 first,
                 uint32_t(indices.size()) - first,
                 part.maxPixelMetres});
            if (dynamic) {
                overlays.push_back({{}, uint32_t(indices.size()), uint32_t(transparent.size())});
                indices.insert(indices.end(), transparent.begin(), transparent.end());
            }
        }
        meshes.clear();
        counts.resize(models.size());
        if ((cities || bayStreets.size()) && moving) {
            auto poses=pedestrianModels();
            ensure(poses.size()==outfits.size(), "Missing pedestrian meshes");
            for (size_t i=0; i<poses.size(); ++i) {
                const auto& pose=poses[i];
                outfits[i]={{},uint32_t(indices.size()),uint32_t(pose.indices.size())};
                uint32_t base=uint32_t(vertices.size());
                vertices.insert(vertices.end(),pose.vertices.begin(),pose.vertices.end());
                for (auto j : pose.indices)
                    indices.push_back(base+j);
            }
        }
        monumentVertices = staticBuffer(vertices.data(), vertices.size() * sizeof(LandmarkVertex),
                                        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        monumentIndices =
            staticBuffer(indices.data(), indices.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        std::printf("Landmarks: %zu groups, %zu triangles\n", monuments.size(), indices.size() / 3);
    }
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.minFilter = si.magFilter = VK_FILTER_LINEAR;
    si.compareEnable = true;
    si.compareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
    VK_TRY(vkCreateSampler(device, &si, nullptr, &samplers[shadowBinding - 1]));
    auto district = loadDistrict(data, terrain, forests);
    if (hasCity)
        facadeDetails.setBay(district);
    if (moving && bayStreets.size())
        bayMobility.prepare(district, bayStreets, terrain);
    table = district.table;
    auto source = [&](int binding, const auto& values,size_t perTile=0) {
        size_t extra = cities ? perTile*citySlots*sizeof(values[0]) : 0;
        if(binding>=20) cityBase[binding-20]=uint32_t(values.size());
        size_t bytes = values.size() * sizeof(values[0]);
        ensure(bytes+extra <= properties.limits.maxStorageBufferRange, "GPU storage buffer limit exceeded");
        sources[binding - objectsBinding] =
            staticBuffer(values.data(), bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,extra);
    };
    source(19, district.groups);
    static_assert(buildingSlots%citySlots==0);
    source(20,district.buildings,buildingSlots/citySlots);
    source(21, district.points,maxVectorPoints);
    source(22, district.triangles,maxVectorIndices);
    source(23, district.trees,maxVectorTrees);
    std::printf("Scene: %zu buildings, %zu trees, %zu groups\n", district.buildings.size(),
                district.trees.size(), district.groups.size());
    if (picker)
        picker->takeBuildings(std::move(district));
}

void Gpu::Impl::readCounters(Slot& s) {
    if (!s.recorded)
        return;
    s.recorded = false;
    stats = s.direct;
    peaks.cars = std::max(peaks.cars, stats.cars);
    peaks.people = std::max(peaks.people, stats.people);
    peaks.boats = std::max(peaks.boats, stats.boats);
    if (!s.hasCounts)
        return;
    s.hasCounts = false;
    auto* draws = static_cast<const Batch*>(s.counters.map);
    for (uint32_t i = 0; i < table.draws.size(); i++) {
        auto b = draws[i];
        if (i >= passBatches)
            stats.casters += b.instances;
        else {
            if (i < farTree)
                stats.buildings += b.instances;
            else if (i < 15)
                stats.trees += b.instances;
            if (i > 0 && i < farTree)
                stats.full += b.instances;
            stats.triangles += b.instances * b.vertices / 3;
        }
        if (b.words & 0x80000000u)
            ++stats.overflows;
    }
    peaks.buildings = std::max(peaks.buildings, stats.buildings);
    peaks.full = std::max(peaks.full, stats.full);
    peaks.trees = std::max(peaks.trees, stats.trees);
    peaks.casters = std::max(peaks.casters, stats.casters);
    peaks.triangles = std::max(peaks.triangles, stats.triangles);
    peaks.overflows += stats.overflows;
}
void Gpu::Impl::occupants(Slot& s, const Frame& frame) {
    std::fill(counts.begin(), counts.end(), 0u);
    positions.clear();
    if (models.empty() || frame.eye.y > 8500)
        return;
    if(frame.site.w==4.f) {
        auto eye=geographic(frame.camera);
        sailRivers(eye,frame.forwardTime.w,positions);
        float scale=frame.site.z/float(radius*std::cos(eye.lat*rad));
        for(auto& boat:positions) {
            boat.model+=firstFerry;
            boat.x=frame.site.x+boat.x*scale;
            boat.z+=frame.site.y;
        }
        if (cities)
            streetLife.sample(*cities, cityMap, frame, surfaceData, firstStreet, positions);
    } else if (traffic && frame.site.w==1.f) {
        if (frame.eye.y < 3000)
            traffic->sample(frame.forwardTime.w, surfaceData, positions);
        if (bayStreets.size() && frame.world.w != 2.f && frame.eye.y < 2600.f)
            bayMobility.sample(bayStreets, facadeDetails.bayRoads(), frame, surfaceData, firstStreet, positions);
        for (auto boat : sail(frame.forwardTime.w)) {
            boat.model += firstBoat;
            positions.push_back(boat);
        }
    } else return;
    auto hidden = [&](const Vehicle& v) {
        float x = v.x - frame.site.x, z = v.z - frame.site.y, y = v.y - frame.eye.y;
        float range = v.model < firstBoat ? 2600.f : 15000.f;
        return x * x + y * y + z * z > range * range;
    };
    std::erase_if(positions, hidden);
    ensure(positions.size() <= vehicleLimit, "Vehicle buffer exceeded");
    for (auto& v : positions)
        ++counts.at(v.model);
    // Counting sort directly into the active, fence-protected upload buffer.
    auto* dst = static_cast<Vehicle*>(s.vehicles.map);
    std::array<unsigned, 128> offsets{};
    ensure(counts.size() < offsets.size(), "Too many vehicle types");
    for (size_t i = 1; i < counts.size(); i++)
        offsets[i] = offsets[i - 1] + counts[i - 1];
    for (auto& v : positions)
        dst[offsets[v.model]++] = v;
}
void Gpu::Impl::selectDistrict(Slot& s, const Frame& frame) {
    s.direct = {};
    s.recorded = true;
    occupants(s, frame);
    buildDecks(s,frame);
    s.nightCount = 0;
    if (cities && frame.sun.y < .025f && frame.world.w == 0.f) {
        auto* lamps = static_cast<Float4*>(s.nightInstances.map);
        s.nightCount = cities->nightLights(frame,{lamps,maxNightLights});
        s.nightCount += airfieldLights(runways,{lamps+s.nightCount,maxAirfieldLights});
    }
    details.clear();
    people.clear();
    if (cities && frame.site.w == 4.f && cityGroups && frame.world.w != 2.f) {
        if (moving)
            pedestrians.sample(*cities,cityMap,frame,surfaceData,people,walkers);
        facadeDetails.sample(*cities, cityMap, frame, surfaceData, details);
    } else if (hasCity && frame.site.w == 1.f && frame.world.w != 2.f) {
        if (moving && bayStreets.size() && frame.eye.y < 2600.f)
            bayMobility.walkers(frame, surfaceData, people, walkers);
        facadeDetails.sampleBay(frame, surfaceData, details);
    }
    ensure(people.size() <= maxPedestrians, "Pedestrian buffer exceeded");
    if (!people.empty())
        std::memcpy(s.pedestrianInstances.map, people.data(), people.size() * sizeof(Pedestrian));
    ensure(details.size() <= maxFacadeDetails, "Facade detail buffer exceeded");
    s.facades = uint32_t(details.size());
    if (s.facades)
        std::memcpy(s.facadeInstances.map, details.data(), details.size() * sizeof(FacadePart));
    lighting.sample(*static_cast<StreetLightGrid*>(s.streetLighting.map), frame, cityMap, surfaceData,
                    positions, details);
    auto cmd = s.cmd;
    const auto& active = scene(frame);
    auto range = active.region[unsigned(frame.site.w)];
    uint32_t count = frame.site.w==4 ? cityGroups : range.buildings + (frame.surfaceOrigin.w < 0 ? 0 : range.trees);
    if (count > 0 || surveyGroups || distantGroups) {
        auto dependency = [&](VkPipelineStageFlags src, VkAccessFlags writes, VkPipelineStageFlags dst,
                              VkAccessFlags reads) {
            VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            mb.srcAccessMask = writes;
            mb.dstAccessMask = reads;
            vkCmdPipelineBarrier(cmd, src, dst, 0, 1, &mb, 0, nullptr, 0, nullptr);
        };
        vkCmdUpdateBuffer(cmd, s.output.buffer, 0, sizeof(Commands), active.draws.data());
        vkCmdFillBuffer(cmd, s.visibility.buffer, 0, active.maskWords * sizeof(uint32_t), 0);
        dependency(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                   VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipelines[Cull]);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipelineLayout, 0, 1, &s.bindings, 0,
                                nullptr);
        auto dispatch=[&](uint32_t groups,uint32_t layers){
            // A page dispatch uses x for 64-feature batches and y for
            // tile index. A survey dispatch uses the static group table.
            for(uint32_t first=0;first<groups;){
                uint32_t batch=std::min(groups-first,properties.limits.maxComputeWorkGroupCount[0]);
                uint32_t index=layers==1?range.first+first:layers==citySlots?UINT32_MAX:UINT32_MAX-1;
                uint32_t params[]={index,range.firstTree,range.crowns,active.maskWords};
                vkCmdPushConstants(cmd,pipelineLayout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(params),params);
                vkCmdDispatch(cmd,batch,layers,1);
                first+=batch;
            }
        };
        dispatch(count,frame.site.w==4?citySlots:1);
        dispatch(distantGroups,skylineSlots);
        dispatch(surveyGroups,1);
        dependency(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                   VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipelines[Compact]);
        vkCmdDispatch(cmd, frame.shadow.w > 0 ? 2 * passBatches : passBatches, 1, 1);
        dependency(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT,
                   VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_INPUT_BIT |
                       VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
                   VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT |
                       VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_SHADER_READ_BIT);
        s.hasCounts = true;
    }
    constexpr auto depth = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    constexpr auto sampled = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    constexpr auto tests =
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    this->mark(s,Selection);
    if (frame.shadow.w > 0.) {
        barrier(cmd, s.shadow, VK_IMAGE_LAYOUT_UNDEFINED, depth, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, tests, 0,
                VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
        VkRenderingAttachmentInfo attachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        attachment.imageView = s.shadow.view;
        attachment.imageLayout = depth;
        attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachment.clearValue.depthStencil = {0, 0};
        VkRenderingInfo render{VK_STRUCTURE_TYPE_RENDERING_INFO};
        render.renderArea.extent = {shadowSize, shadowSize};
        render.layerCount = 1;
        render.pDepthAttachment = &attachment;
        vkCmdBeginRendering(cmd, &render);
        const bool close = frame.shadow.w > 1.f;
        const uint32_t district = close ? shadowAtlas::farSide : shadowSize;
        VkViewport viewport{0, 0, float(district), float(district), 0, 1};
        VkRect2D clip{{0, 0}, {district, district}};
        vkCmdSetViewport(cmd, 0, 1, &viewport);
        vkCmdSetScissor(cmd, 0, 1, &clip);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 0, 1, &s.bindings, 0,
                                nullptr);
        renderDistrict(s, frame, true);
        if (close) {
            // The scissor selects a small region of the magnified viewport.
            // At ground level this puts a texel every 12.5 cm.
            constexpr float size = shadowAtlas::view, origin = shadowAtlas::center - size * .5f;
            float x = std::nearbyint(shadowAtlas::travel * frame.forwardTime.x);
            float y = std::nearbyint(shadowAtlas::travel * frame.forwardTime.z);
            viewport = {shadowAtlas::farSide + origin + x, origin + y, size, size, 0, 1};
            clip = {{int32_t(shadowAtlas::farSide), 0}, {shadowAtlas::nearSide, shadowAtlas::nearSide}};
            vkCmdSetViewport(cmd, 0, 1, &viewport);
            vkCmdSetScissor(cmd, 0, 1, &clip);
            // Cull landmark groups to this tile on the CPU. The shader
            // keeps the original uniform and compacted instance buffers.
            Frame tile = frame;
            float pitch = 1.f / (tile.shadow.z * size);
            tile.shadow.x -= pitch * x;
            tile.shadow.y -= pitch * y;
            tile.shadow.z *= size / shadowAtlas::nearSide;
            renderDistrict(s, tile, true);
        }
        vkCmdEndRendering(cmd);
        barrier(cmd, s.shadow, depth, sampled, tests, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    } else if (!s.shadowReady) {
        barrier(cmd, s.shadow, VK_IMAGE_LAYOUT_UNDEFINED, sampled, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, VK_ACCESS_SHADER_READ_BIT);
    }
    this->mark(s,Shadows);
    if (((hasCity && frame.site.w == 1) || frame.site.w==4) && frame.eye.y < 2600.f) {
        reflectDistrict(s, frame);
    } else if (!s.shadowReady) {
        barrier(cmd, s.reflection, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0,
                VK_ACCESS_SHADER_READ_BIT, 0, s.reflection.mips);
    }
    s.shadowReady = true;
}

// The tide plane is at chart height zero. A separate small target keeps
// reflected geometry available even when the object lies above the screen.
void Gpu::Impl::reflectDistrict(Slot& s, const Frame& frame) {
    auto cmd = s.cmd;
    constexpr auto colorLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    constexpr auto depthLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    constexpr auto outputs = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    barrier(cmd, s.reflection, VK_IMAGE_LAYOUT_UNDEFINED, colorLayout, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            outputs, 0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
    barrier(cmd, s.mirrorDepth, VK_IMAGE_LAYOUT_UNDEFINED, depthLayout, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, 0,
            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = s.mirrorTarget ? s.mirrorTarget : s.reflection.view;
    color.imageLayout = colorLayout;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depth.imageView = s.mirrorDepth.view;
    depth.imageLayout = depthLayout;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    VkRenderingInfo render{VK_STRUCTURE_TYPE_RENDERING_INFO};
    render.renderArea.extent = mirrorExtent;
    render.layerCount = 1;
    render.colorAttachmentCount = 1;
    render.pColorAttachments = &color;
    render.pDepthAttachment = &depth;
    vkCmdBeginRendering(cmd, &render);
    VkViewport viewport{0, 0, float(mirrorExtent.width), float(mirrorExtent.height), 0, 1};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &render.renderArea);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 0, 1, &s.bindings, 0,
                            nullptr);
    renderDistrict(s, frame, false, true);
    if(frame.site.w==1 || cityMap.reflection.y>0.f){
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines[MirrorLand]);
        vkCmdBindIndexBuffer(cmd, index.buffer, 0, VK_INDEX_TYPE_UINT16);
        vkCmdDrawIndexed(cmd, drawIndices, 16, 0, 0, 0);
    }
    renderLamps(s, frame, true);
    vkCmdEndRendering(cmd);
    filterMips(cmd, s.reflection, mirrorExtent, colorLayout, outputs, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
}

void Gpu::Impl::renderVehicleBlend(Slot& s) {
    if (!people.empty()) {
        VkDeviceSize zero=0;
        vkCmdBindPipeline(s.cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipelines[FootShadow]);
        vkCmdBindVertexBuffers(s.cmd,1,1,&s.pedestrianInstances.buffer,&zero);
        vkCmdDraw(s.cmd,6,uint32_t(people.size()),0,0);
        s.direct.triangles+=uint32_t(people.size())*2;
    }
    if (positions.empty())
        return;
    uint32_t first = 0;
    bool bound = false;
    for (size_t i = 0; i < counts.size(); ++i) {
        const auto& mesh = overlays[i];
        if (counts[i] && mesh.count) {
            if (!bound) {
                const VkBuffer buffers[] = {monumentVertices.buffer, s.vehicles.buffer};
                constexpr VkDeviceSize offsets[] = {0, 0};
                vkCmdBindPipeline(s.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines[VehicleBlend]);
                vkCmdBindVertexBuffers(s.cmd, 0, 2, buffers, offsets);
                vkCmdBindIndexBuffer(s.cmd, monumentIndices.buffer, 0, VK_INDEX_TYPE_UINT32);
                bound = true;
            }
            vkCmdDrawIndexed(s.cmd, mesh.count, counts[i], mesh.first, 0, first);
            s.direct.triangles += mesh.count / 3 * counts[i];
        }
        first += counts[i];
    }
}
void Gpu::Impl::renderLamps(Slot& s, const Frame& frame, bool mirror) {
    bool world = frame.site.w == 4;
    uint32_t count = world ? sightLampCount : frame.site.w == 1.f ? lampCount : 0u;
    uint32_t bank = world ? s.quayLamps : 0;
    if ((!count && !bank && !s.nightCount) || frame.sun.y >= .025f)
        return;
    vkCmdBindPipeline(s.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines[mirror ? MirrorLamps : Lamps]);
    auto draw = [&](Buffer& vertices, VkDeviceSize offset, uint32_t amount) {
        if (amount) {
            vkCmdBindVertexBuffers(s.cmd, 0, 1, &vertices.buffer, &offset);
            vkCmdDraw(s.cmd, 6, amount, 0, 0);
        }
    };
    draw(world ? sightLamps : lampVertices, 0, count);
    draw(s.quayInstances, sizeof(Quay) * maxQuays, bank);
    draw(s.nightInstances, 0, s.nightCount);
    if (!mirror)
        s.direct.triangles += 2 * (count + bank + s.nightCount);
}
void Gpu::Impl::renderDistrict(Slot& s, const Frame& frame, bool depth, bool mirror) {
    if (frame.site.w == 0)
        return;
    auto cmd = s.cmd;
    auto graphics = VK_PIPELINE_BIND_POINT_GRAPHICS;
    const bool world=frame.site.w==4.f;
    if ((frame.site.w == 1.f && hasCity && !monuments.empty()) || (world && !sights.empty())) {
        vkCmdBindPipeline(cmd, graphics, pipelines[mirror ? MirrorMarks : depth ? MarksDepth : Marks]);
        VkDeviceSize zero = 0;
        auto& vertices=world?sightVertices:monumentVertices;
        auto& indices=world?sightIndices:monumentIndices;
        auto& parts=world?sights:monuments;
        vkCmdBindVertexBuffers(cmd,0,1,&vertices.buffer,&zero);
        vkCmdBindIndexBuffer(cmd,indices.buffer,0,VK_INDEX_TYPE_UINT32);
        for (uint32_t i=0;i<parts.size();++i) {
            auto m=parts[i];
            auto b = m.bound;
            if (m.maxPixelMetres > 0.f) {
                // The same trim drops out in the colour, shadow and reflection passes.
                float pitch = 2.f * frame.upTan.w / frame.viewport.y;
                float x = b.x - frame.site.x, y = b.y - frame.eye.y, z = b.z - frame.site.y;
                float limit = b.w + m.maxPixelMetres / pitch;
                if (x * x + y * y + z * z > limit * limit)
                    continue;
            }
            if(world){
                auto base=cityMap.landmarks[i];
                if(base.w==0)continue;
                b.x+=base.x;b.y+=base.y;b.z+=base.z;
            }
            if (depth) {
                auto beam = frame.beamDirection();
                float limit = .5f / frame.shadow.z + b.w / beam.y;
                float x = b.x - frame.shadow.x - b.y * beam.x / beam.y;
                float z = b.z - frame.shadow.y - b.y * beam.z / beam.y;
                if (std::max(std::abs(x), std::abs(z)) > limit)
                    continue;
            } else {
                float x = b.x - frame.site.x, z = b.z - frame.site.y;
                float y = (mirror ? 2.f * cityMap.reflection.x - b.y : b.y) - frame.eye.y;
                auto project = [&](Float4 v) { return v.x * x + v.y * y + v.z * z; };
                float f = project(frame.forwardTime);
                // Inflate for the chart-to-sphere correction at long range.
                float r = b.w + 10 + .0015f * (std::abs(x) + std::abs(z)) + (x * x + z * z) * frame.world.y;
                auto outside = [&](float coord, float tangent) {
                    return coord > f*tangent + r*std::sqrt(1.f+tangent*tangent);
                };
                auto projection = frame.mirrorView;
                float side = frame.rightTan.w / (mirror ? projection.x : 1.f);
                float above = mirror ? -projection.w : 1.f;
                float below = mirror ? (1.f-projection.z)/projection.y : 1.f;
                float vertical = project(frame.upTan);
                if (f < -r || outside(std::abs(project(frame.rightTan)),side) ||
                    outside(vertical,above*frame.upTan.w) || outside(-vertical,below*frame.upTan.w))
                    continue;
            }
            if (!depth && !mirror)
                s.direct.triangles += m.count / 3;
            vkCmdDrawIndexed(cmd,m.count,1,m.first,0,(world?2*i:0u)+(depth?1u:0u));
        }
    }
    if (world && s.bankCount){
        VkDeviceSize offset=0;
        vkCmdBindPipeline(cmd, graphics, pipelines[mirror?MirrorBanks:depth?BanksDepth:Banks]);
        vkCmdBindVertexBuffers(cmd,0,1,&s.bankInstances.buffer,&offset);
        vkCmdDraw(cmd,bankVertices,s.bankCount,0,0);
        if(!mirror && !depth)s.direct.triangles+=s.bankCount*(bankVertices/3);
    }
    if (world && s.quays) {
        VkDeviceSize offset = 0;
        vkCmdBindPipeline(cmd, graphics, pipelines[mirror ? MirrorWaterfront : depth ? WaterfrontDepth : Waterfront]);
        vkCmdBindVertexBuffers(cmd, 0, 1, &s.quayInstances.buffer, &offset);
        vkCmdDraw(cmd, quayVertices, s.quays, 0, 0);
        if (!mirror && !depth) s.direct.triangles+=s.quays*(quayVertices/3);
    }
    if(world && s.decks){
        VkDeviceSize start=0;
        vkCmdBindPipeline(cmd,graphics,pipelines[mirror?MirrorDecks:depth?DecksDepth:Decks]);
        vkCmdBindVertexBuffers(cmd,0,1,&s.deckInstances.buffer,&start);
        constexpr unsigned vertices=14*36;
        vkCmdDraw(cmd,vertices,s.decks,0,0);
        if(!mirror&&!depth)s.direct.triangles+=s.decks*(vertices/3);
    }
    if (!positions.empty()) {
        VkDeviceSize zero = 0;
        vkCmdBindPipeline(cmd, graphics, pipelines[mirror ? MirrorBoats : depth ? CarsDepth : Cars]);
        vkCmdBindVertexBuffers(cmd,0,1,&monumentVertices.buffer,&zero);
        vkCmdBindIndexBuffer(cmd,monumentIndices.buffer,0,VK_INDEX_TYPE_UINT32);
        vkCmdBindVertexBuffers(cmd, 1, 1, &s.vehicles.buffer, &zero);
        uint32_t first = 0;
        for (size_t i = 0; i < counts.size(); i++) {
            if (counts[i] && (!mirror || i >= firstBoat)) {
                if (!depth && !mirror) {
                    s.direct.triangles += models[i].count / 3 * counts[i];
                    if (i >= firstBoat)
                        s.direct.boats += counts[i];
                    else if (isStreetVehicle(uint32_t(i), firstStreet))
                        s.direct.cars += counts[i];
                }
                vkCmdDrawIndexed(cmd, models[i].count, counts[i], models[i].first, 0, first);
            }
            first += counts[i];
        }
    }
    if (!s.hasCounts)
        return;
    const auto& active = scene(frame);
    auto range = active.region[unsigned(frame.site.w)];
    auto draw = [&](uint32_t from, uint32_t to, RenderPass pass) {
        vkCmdBindPipeline(cmd, graphics, pipelines[pass]);
        for (uint32_t i = from; i < to; i++) {
            uint32_t bin = i + (depth ? passBatches : 0);
            auto& b = active.draws[bin];
            if (!b.capacity)
                continue;
            VkDeviceSize offset = sizeof(Commands) + VkDeviceSize(b.start) * 8;
            vkCmdBindVertexBuffers(cmd, 0, 1, &s.output.buffer, &offset);
            vkCmdDrawIndirect(cmd, s.output.buffer, sizeof(Batch) * bin, 1, sizeof(Batch));
        }
    };
    if (!mirror && !people.empty()) {
        const VkBuffer buffers[]={monumentVertices.buffer,s.pedestrianInstances.buffer};
        constexpr VkDeviceSize offsets[]={0,0};
        vkCmdBindPipeline(cmd,graphics,pipelines[depth ? WalkersDepth : Walkers]);
        vkCmdBindVertexBuffers(cmd,0,2,buffers,offsets);
        vkCmdBindIndexBuffer(cmd,monumentIndices.buffer,0,VK_INDEX_TYPE_UINT32);
        uint32_t first=0;
        for (size_t i=0; i<walkers.size(); ++i) {
            if(!walkers[i])continue;
            // The coarsest mesh casts the silhouette of the same outfit.
            const auto& mesh=outfits[depth ? i-i%3+2 : i];
            vkCmdDrawIndexed(cmd,mesh.count,walkers[i],mesh.first,0,first);
            first+=walkers[i];
            if (!depth)s.direct.triangles += mesh.count/3*walkers[i];
        }
        if (!depth)s.direct.people = first;
    }
    if (!mirror && s.facades) {
        VkDeviceSize start = 0;
        vkCmdBindPipeline(cmd, graphics, pipelines[depth ? FacadesDepth : Facades]);
        vkCmdBindVertexBuffers(cmd, 0, 1, &s.facadeInstances.buffer, &start);
        vkCmdDraw(cmd, 36, s.facades, 0, 0);
        if (!depth) s.direct.triangles += s.facades * 12;
    }
    if (range.buildings) {
        draw(0, farTree, mirror ? MirrorCity : depth ? CityDepth : City);
        if (!mirror)
            draw(15, 16, depth ? CityDepth : City);
    }
    if (range.trees && frame.surfaceOrigin.w >= 0 && (!mirror || cityMap.reflection.y>0.f))
        draw(farTree, 15, mirror ? MirrorForest : depth ? ForestDepth : Forest);
}
} // namespace frog
