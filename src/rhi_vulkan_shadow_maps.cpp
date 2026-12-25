// Shadow map arrays: creating them and recording their depth passes. The sun's
// cascades and the spot lights differ only in who fits the light matrices
// (rhi_vulkan_shadow.cpp, rhi_vulkan_spot_shadow.cpp).

#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_terrain.hpp"

#include <algorithm>

namespace {

bool make_view(dai_renderer *r, const ShadowMaps &maps, VkImageViewType type, uint32_t first, uint32_t count,
               VkImageView *out) {
    VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vi.image = maps.image; vi.viewType = type;
    vi.format = VK_FORMAT_D32_SFLOAT;
    vi.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, first, count };
    return vkCreateImageView(r->dev, &vi, nullptr, out) == VK_SUCCESS;
}

bool make_memory(dai_renderer *r, ShadowMaps *maps) {
    VkImageCreateInfo ii{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ii.imageType = VK_IMAGE_TYPE_2D; ii.format = VK_FORMAT_D32_SFLOAT;
    ii.extent = { maps->size, maps->size, 1 }; ii.mipLevels = 1; ii.arrayLayers = maps->layers;
    ii.samples = VK_SAMPLE_COUNT_1_BIT; ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(r->dev, &ii, nullptr, &maps->image) != VK_SUCCESS) return false;
    VkMemoryRequirements req; vkGetImageMemoryRequirements(r->dev, maps->image, &req);
    VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = vk_find_mem(r->phys, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    return ai.memoryTypeIndex != UINT32_MAX && vkAllocateMemory(r->dev, &ai, nullptr, &maps->mem) == VK_SUCCESS
        && vkBindImageMemory(r->dev, maps->image, maps->mem, 0) == VK_SUCCESS;
}

void draw_casters(dai_renderer *r, const std::vector<DrawRange> &casters, uint32_t view) {
    uint32_t dyn0 = 0;
    vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 0, 1, &r->frame->dset, 1, &dyn0);
    vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 1, 1,
                            &r->materials[0].set, 0, nullptr);
    // which view this pass writes travels in the push constant slot the
    // shadow vertex stage reads as "extra.w"
    MaterialPush pc = r->materials[0].p;
    pc.extra[3] = (float)view;
    vkCmdPushConstants(r->cmd, r->layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                       0, sizeof(MaterialPush), &pc);
    VkDeviceSize off[2] = { 0, 0 };
    VkBuffer bufs[2] = { r->vbo.buf, r->frame->instances.buf };
    vkCmdBindVertexBuffers(r->cmd, 0, 2, bufs, off);
    vkCmdBindIndexBuffer(r->cmd, r->ibo.buf, 0, VK_INDEX_TYPE_UINT32);
    VkPipeline bound = VK_NULL_HANDLE;
    for (const DrawRange &g : casters) {
        const VkPipeline pipe = g.fading ? r->pipe_shadow_fading : r->pipe_shadow;
        if (pipe != bound) vkCmdBindPipeline(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
        bound = pipe;
        const MeshEntry &me = r->meshes[g.mesh];
        vkCmdDrawIndexed(r->cmd, me.index_count, g.count, me.first_index, me.vertex_offset, g.first);
    }
}

void record_layer(dai_renderer *r, const ShadowMaps &maps, uint32_t layer, const DrawList &draws, uint32_t view) {
    VkRenderingAttachmentInfo da{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    da.imageView = maps.layer[layer]; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    da.clearValue.depthStencil = { 1.0f, 0 };
    VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea = { { 0, 0 }, { maps.size, maps.size } };
    ri.layerCount = 1; ri.pDepthAttachment = &da;
    vkCmdBeginRendering(r->cmd, &ri);
    if (r->shadows) {
        vk_set_full_viewport(r->cmd, maps.size, maps.size);
        if (!draws.shadow[view].empty()) draw_casters(r, draws.shadow[view], view);
        vk_terrain_draw(r, TerrainView::Shadow, (int)view, 0);
    }
    vkCmdEndRendering(r->cmd);
}

// Changes whenever what is drawn does. The pattern of what fades moves from
// picture to picture, so a kept layer would not be the one drawn anew.
uint64_t signature(const dai_renderer *r, const DrawList &draws, uint32_t view) {
    const std::vector<DrawRange> &casters = draws.shadow[view];
    const float noise = vk_antialias_noise(r);
    const bool fading = std::any_of(casters.begin(), casters.end(), [](const DrawRange &g) { return g.fading; });
    return fading ? vk_hash(&noise, sizeof(noise), draws.caster_hash[view]) : draws.caster_hash[view];
}

} // namespace

bool vk_shadow_maps_create(dai_renderer *r, uint32_t size, uint32_t layers, ShadowMaps *out) {
    out->size = size;
    out->layers = layers;
    if (!make_memory(r, out) || !make_view(r, *out, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 0, layers, &out->array)) return false;
    for (uint32_t i = 0; i < layers; ++i)
        if (!make_view(r, *out, VK_IMAGE_VIEW_TYPE_2D, i, 1, &out->layer[i])) return false;
    return true;
}

void vk_shadow_maps_destroy(dai_renderer *r, ShadowMaps *maps) {
    for (VkImageView v : maps->layer)
        if (v) vkDestroyImageView(r->dev, v, nullptr);
    if (maps->array) vkDestroyImageView(r->dev, maps->array, nullptr);
    if (maps->image) vkDestroyImage(r->dev, maps->image, nullptr);
    if (maps->mem) vkFreeMemory(r->dev, maps->mem, nullptr);
    *maps = ShadowMaps{};
}

uint32_t vk_shadow_maps_record(dai_renderer *r, ShadowMaps *maps, uint32_t first_view, uint32_t count,
                               const DrawList &draws, const ShadowSetup &setup) {
    // DEPTH_READ_ONLY -> DEPTH_ATTACHMENT (not UNDEFINED): the layers we skip
    // this frame must keep their contents. The pass always runs, so the image
    // ends up in the layout the descriptor set expects even with nothing drawn.
    vk_barrier(r->cmd, maps->image, VK_IMAGE_ASPECT_DEPTH_BIT,
               maps->readable ? VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
               VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
               VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
               VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
               maps->layers);
    // A layer may only be reused if NOTHING that casts into it moved. The
    // distant cascades cover tens of metres and their light matrix is texel
    // snapped, so it only changes when the camera has actually moved far
    // enough, and a wall lamp never moves. In a fixed camera shot this is ALL
    // of the shadow cost.
    const uint64_t ground = vk_terrain_signature(r);
    uint32_t drawn = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t view = first_view + i;
        const uint64_t hash = signature(r, draws, view) ^ ground;
        bool same = maps->filled[i] && hash == maps->last_hash[i];
        for (int k = 0; k < 16 && same; ++k)
            same = fabsf(setup.viewproj[view].m[k] - maps->last_viewproj[i].m[k]) <= 1e-6f;
        maps->last_viewproj[i] = setup.viewproj[view];
        maps->last_hash[i] = hash;
        maps->filled[i] = true;
        if (same) continue;
        ++drawn;
        record_layer(r, *maps, i, draws, view);
    }
    maps->readable = true;
    vk_barrier(r->cmd, maps->image, VK_IMAGE_ASPECT_DEPTH_BIT,
               VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL,
               VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
               VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
               maps->layers);
    return drawn;
}
