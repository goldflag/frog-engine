#include "gpu_internal.hpp"

namespace frog {
void Gpu::Impl::prepareDistrict(Terrain terrain, const fs::path& data) {
    hasCity = !terrain.bay.empty();
    surfaceData = terrain;
    atlasIndex = buffer(atlasIndexBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    std::memset(atlasIndex.map, 0, atlasIndexBytes);
    if (hasCity) {
        ensure(compressed && properties.limits.maxImageDimension2D >= 8192,
               "San Francisco requires desktop BC textures. Use --no-city for the global viewer.");
        upload(13, terrain.bay.data(), terrain.bay.size_bytes(), resolution, resolution, VK_FORMAT_R16_UNORM);
        auto blocks = [&](int binding, const char* file, uint32_t width, VkFormat format) {
            auto payload = readFile(data / file, mipBytes(width, width));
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
        std::vector<LandmarkVertex> vertices;
        std::vector<uint32_t> indices;
        auto meshes = landmarks();
        if (picker)
            picker->addLandmarks(meshes);
        std::vector<Float4> fixtures;
        for (const auto& mesh : meshes)
            for (auto& lamp : mesh.lights) {
                auto p = lamp.point;
                fixtures.push_back({float(p.x), float(p.y), float(p.z), lamp.red ? -1.f : 1.f});
            }
        lampCount = uint32_t(fixtures.size());
        lampVertices = staticBuffer(fixtures.data(), fixtures.size() * sizeof(Float4),
                                    VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        size_t staticCount = meshes.size();
        if (moving) {
            traffic = std::make_unique<Traffic>(meshes);
            for (auto& model : vehicles())
                meshes.push_back(std::move(model));
            firstBoat = uint32_t(meshes.size() - staticCount);
            for (auto& model : watercraft())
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
            for (auto i : part.indices)
                indices.push_back(base + i);
            auto& records = monuments.size() < staticCount ? monuments : models;
            records.push_back(
                {{float(center.x), float(center.y), float(center.z), float(.5 * length(high - low) + 5)},
                 first,
                 uint32_t(part.indices.size())});
        }
        meshes.clear();
        counts.resize(models.size());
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
    table = district.table;
    auto source = [&](int binding, const auto& values) {
        size_t bytes = values.size() * sizeof(values[0]);
        ensure(bytes <= properties.limits.maxStorageBufferRange, "GPU storage buffer limit exceeded");
        sources[binding - objectsBinding] =
            staticBuffer(values.data(), bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    };
    source(19, district.groups);
    source(20, district.buildings);
    source(21, district.points);
    source(22, district.triangles);
    source(23, district.trees);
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
    if (!traffic || frame.site.w != 1 || frame.eye.y > 8500)
        return;
    if (frame.eye.y < 3000)
        traffic->sample(frame.forwardTime.w, surfaceData, positions);
    for (auto boat : sail(frame.forwardTime.w)) {
        boat.model += firstBoat;
        positions.push_back(boat);
    }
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
    std::array<unsigned, 64> offsets{};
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
    auto cmd = s.cmd;
    auto range = table.region[unsigned(frame.site.w)];
    uint32_t count = range.buildings + (frame.surfaceOrigin.w < 0 ? 0 : range.trees);
    if (count > 0) {
        auto dependency = [&](VkPipelineStageFlags src, VkAccessFlags writes, VkPipelineStageFlags dst,
                              VkAccessFlags reads) {
            VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            mb.srcAccessMask = writes;
            mb.dstAccessMask = reads;
            vkCmdPipelineBarrier(cmd, src, dst, 0, 1, &mb, 0, nullptr, 0, nullptr);
        };
        vkCmdUpdateBuffer(cmd, s.output.buffer, 0, sizeof(Commands), table.draws.data());
        vkCmdFillBuffer(cmd, s.visibility.buffer, 0, table.maskWords * sizeof(uint32_t), 0);
        dependency(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                   VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipelines[Cull]);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipelineLayout, 0, 1, &s.bindings, 0,
                                nullptr);
        for (uint32_t dispatched = 0; dispatched < count;) {
            uint32_t batch = std::min(count - dispatched, properties.limits.maxComputeWorkGroupCount[0]);
            uint32_t params[] = {range.first + dispatched, range.firstTree, range.crowns, table.maskWords};
            vkCmdPushConstants(cmd, pipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(params), params);
            vkCmdDispatch(cmd, batch, 1, 1);
            dispatched += batch;
        }
        dependency(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                   VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipelines[Compact]);
        vkCmdDispatch(cmd, frame.shadow.w > 0 ? 2 * passBatches : passBatches, 1, 1);
        dependency(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT,
                   VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_INPUT_BIT |
                       VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT |
                       VK_ACCESS_TRANSFER_READ_BIT);
        s.hasCounts = true;
    }
    constexpr auto depth = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    constexpr auto sampled = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    constexpr auto tests =
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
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
        VkViewport viewport{0, 0, float(shadowSize), float(shadowSize), 0, 1};
        vkCmdSetViewport(cmd, 0, 1, &viewport);
        vkCmdSetScissor(cmd, 0, 1, &render.renderArea);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 0, 1, &s.bindings, 0,
                                nullptr);
        renderDistrict(s, frame, true);
        vkCmdEndRendering(cmd);
        barrier(cmd, s.shadow, depth, sampled, tests, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    } else if (!s.shadowReady) {
        barrier(cmd, s.shadow, VK_IMAGE_LAYOUT_UNDEFINED, sampled, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, VK_ACCESS_SHADER_READ_BIT);
    }
    if (hasCity && frame.site.w == 1 && frame.eye.y < 2600.f) {
        reflectDistrict(s, frame);
    } else if (!s.shadowReady) {
        barrier(cmd, s.reflection, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0,
                VK_ACCESS_SHADER_READ_BIT);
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
    color.imageView = s.reflection.view;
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
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines[MirrorLand]);
    vkCmdBindIndexBuffer(cmd, index.buffer, 0, VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexed(cmd, drawIndices, 16, 0, 0, 0);
    renderLamps(s, frame, true);
    vkCmdEndRendering(cmd);
    barrier(cmd, s.reflection, colorLayout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, outputs,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
            VK_ACCESS_SHADER_READ_BIT);
}

void Gpu::Impl::renderLamps(Slot& s, const Frame& frame, bool mirror) {
    if (!lampCount || frame.site.w != 1 || frame.sun.y >= .025f)
        return;
    VkDeviceSize zero = 0;
    vkCmdBindPipeline(s.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines[mirror ? MirrorLamps : Lamps]);
    vkCmdBindVertexBuffers(s.cmd, 0, 1, &lampVertices.buffer, &zero);
    vkCmdDraw(s.cmd, 6, lampCount, 0, 0);
    if (!mirror)
        s.direct.triangles += 2 * lampCount;
}
void Gpu::Impl::renderDistrict(Slot& s, const Frame& frame, bool depth, bool mirror) {
    if (frame.site.w == 0)
        return;
    auto cmd = s.cmd;
    auto graphics = VK_PIPELINE_BIND_POINT_GRAPHICS;
    if (frame.site.w == 1.f && hasCity && !monuments.empty()) {
        vkCmdBindPipeline(cmd, graphics, pipelines[mirror ? MirrorMarks : depth ? MarksDepth : Marks]);
        VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &monumentVertices.buffer, &zero);
        vkCmdBindIndexBuffer(cmd, monumentIndices.buffer, 0, VK_INDEX_TYPE_UINT32);
        for (auto m : monuments) {
            auto b = m.bound;
            if (depth) {
                float limit = .5f / frame.shadow.z + b.w / frame.sun.y;
                float x = b.x - frame.shadow.x - b.y * frame.sun.x / frame.sun.y;
                float z = b.z - frame.shadow.y - b.y * frame.sun.z / frame.sun.y;
                if (std::max(std::abs(x), std::abs(z)) > limit)
                    continue;
            } else {
                float x = b.x - frame.site.x, z = b.z - frame.site.y;
                float y = (mirror ? -b.y : b.y) - frame.eye.y;
                auto project = [&](Float4 v) { return v.x * x + v.y * y + v.z * z; };
                float f = project(frame.forwardTime);
                // Inflate for the chart-to-sphere correction at long range.
                float r = b.w + 10 + .0015f * (std::abs(x) + std::abs(z)) + (x * x + z * z) * frame.world.y;
                auto miss = [&](Float4 v) {
                    return std::abs(project(v)) > f * v.w + r * std::sqrt(1 + v.w * v.w);
                };
                if (f < -r || miss(frame.rightTan) || miss(frame.upTan))
                    continue;
            }
            if (!depth && !mirror)
                s.direct.triangles += m.count / 3;
            vkCmdDrawIndexed(cmd, m.count, 1, m.first, 0, depth ? 1 : 0);
        }
    }
    if (traffic && !positions.empty() && frame.site.w == 1.f) {
        VkDeviceSize zero = 0;
        vkCmdBindPipeline(cmd, graphics, pipelines[mirror ? MirrorBoats : depth ? CarsDepth : Cars]);
        vkCmdBindVertexBuffers(cmd, 1, 1, &s.vehicles.buffer, &zero);
        uint32_t first = 0;
        for (size_t i = 0; i < counts.size(); i++) {
            if (counts[i] && (!mirror || i >= firstBoat)) {
                if (!depth && !mirror) {
                    s.direct.triangles += models[i].count / 3 * counts[i];
                    if (i >= firstBoat)
                        s.direct.boats += counts[i];
                    else
                        s.direct.cars += counts[i];
                }
                vkCmdDrawIndexed(cmd, models[i].count, counts[i], models[i].first, 0, first);
            }
            first += counts[i];
        }
    }
    if (!s.hasCounts)
        return;
    auto range = table.region[unsigned(frame.site.w)];
    auto draw = [&](uint32_t from, uint32_t to, RenderPass pass) {
        vkCmdBindPipeline(cmd, graphics, pipelines[pass]);
        for (uint32_t i = from; i < to; i++) {
            uint32_t bin = i + (depth ? passBatches : 0);
            auto& b = table.draws[bin];
            if (!b.capacity)
                continue;
            VkDeviceSize offset = sizeof(Commands) + VkDeviceSize(b.start) * 8;
            vkCmdBindVertexBuffers(cmd, 0, 1, &s.output.buffer, &offset);
            vkCmdDrawIndirect(cmd, s.output.buffer, sizeof(Batch) * bin, 1, sizeof(Batch));
        }
    };
    if (range.buildings) {
        draw(0, farTree, mirror ? MirrorCity : depth ? CityDepth : City);
        if (mirror)
            return;
        draw(15, 16, depth ? CityDepth : City);
    }
    if (!mirror && range.trees && frame.surfaceOrigin.w >= 0)
        draw(farTree, 15, depth ? ForestDepth : Forest);
}
} // namespace frog
