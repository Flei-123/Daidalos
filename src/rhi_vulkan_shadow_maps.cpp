// Shadow map arrays: creating them and recording their depth passes. The sun's
// cascades and the lamps differ only in who fits the light matrices
// (rhi_vulkan_shadow.cpp, rhi_vulkan_lamp_shadow.cpp).

#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_image.hpp"
#include "rhi_vulkan_pipeline.hpp"
#include "rhi_vulkan_terrain.hpp"

#include <algorithm>
#include <cmath>

namespace {

// In texels of a map of the sun. The bias that hides self shadowing (shadow_maps.glsl)
// starts at one, so a caster this far from its place in the map does not shade itself.
const float UNSEEN_MOVE = 0.25f;

// While a player watches, a map whose casters moved, but whose light did not, may be some
// frames old: a swaying lamp far away would else cost as much as the scene itself.
uint32_t frames_between(uint32_t view) {
    const uint32_t CASCADES[DAI_SHADOW_CASCADES] = { 1, 2, 4 }, LAMPS = 2, RAIN = 10;
    if (view < DAI_SHADOW_CASCADES) return CASCADES[view];
    return view == DAI_RAIN_VIEW ? RAIN : LAMPS;
}

// Particles are lit in the vertex stage.
const VkPipelineStageFlags2 READERS = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;

bool same_view(const Mat4 &a, const Mat4 &b) {
    return std::equal(a.m, a.m + 16, b.m, [](float x, float y) { return std::fabs(x - y) <= 1e-6f; });
}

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

// Which view a pass writes travels in the numbers of the material, for shadow.vert.
void bind_caster_material(dai_renderer *r, uint32_t material, uint32_t view) {
    const MaterialEntry &mat = r->materials[material];
    MaterialPush pc = mat.p;
    pc.extra[3] = (float)view;
    vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 1, 1, &mat.set, 0, nullptr);
    vkCmdPushConstants(r->cmd, r->layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                       0, sizeof(MaterialPush), &pc);
}

void draw_casters(dai_renderer *r, const std::vector<DrawRange> &casters, uint32_t view) {
    uint32_t dyn0 = 0;
    vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 0, 1, &r->frame->dset, 1, &dyn0);
    VkDeviceSize off[2] = { 0, 0 };
    VkBuffer bufs[2] = { r->vbo.buf, r->frame->instances.buf };
    vkCmdBindVertexBuffers(r->cmd, 0, 2, bufs, off);
    vkCmdBindIndexBuffer(r->cmd, r->ibo.buf, 0, VK_INDEX_TYPE_UINT32);
    const uint32_t NOTHING = 0xFFFFFFFFu, WHOLE = 0;     // whole casters all look like the default material
    uint32_t bound_material = NOTHING, bound_bits = NOTHING;
    const ScenePipeline *bound_pipe = nullptr;
    for (const DrawRange &g : casters) {
        const bool holes = vk_cut_out(r, g);
        ScenePipeline *pipe = holes ? r->pipe_shadow_holes : r->pipe_shadow;
        const uint32_t bits = vk_material_bits(r, g) & pipe->reads;
        if ((pipe != bound_pipe || bits != bound_bits) && !vk_bind_scene_pipeline(r, pipe, bits)) continue;
        bound_pipe = pipe;
        bound_bits = bits;
        const uint32_t material = holes ? g.material : WHOLE;
        if (material != bound_material) bind_caster_material(r, material, view);
        bound_material = material;
        const MeshEntry &me = r->meshes[g.mesh];
        vkCmdDrawIndexed(r->cmd, me.index_count, g.count, me.first_index, me.vertex_offset, g.first);
        r->last_shadow_triangles += me.index_count / 3 * g.count;
    }
}

void record_layer(dai_renderer *r, const ShadowMaps &maps, uint32_t layer, const DrawList &draws, uint32_t view) {
    VkRenderingAttachmentInfo da{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    da.imageView = maps.layer[layer]; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    da.clearValue.depthStencil = { DAI_DEPTH_CLEAR, 0 };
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

} // namespace

bool vk_shadow_maps_create(dai_renderer *r, uint32_t size, uint32_t layers, ShadowMaps *out) {
    out->size = size;
    out->layers = layers;
    if (!make_memory(r, out) || !make_view(r, *out, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 0, layers, &out->array)) return false;
    for (uint32_t i = 0; i < layers; ++i)
        if (!make_view(r, *out, VK_IMAGE_VIEW_TYPE_2D, i, 1, &out->layer[i])) return false;
    // Every set names some map, also before the first shadow is drawn into it.
    OutsideFrame commands(r);
    vk_barrier(r->cmd, out->image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL,
               VK_PIPELINE_STAGE_2_NONE, 0, READERS, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, layers);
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
                               DrawList &draws, const ShadowSetup &setup) {
    // DEPTH_READ_ONLY -> DEPTH_ATTACHMENT (not UNDEFINED): the layers we skip
    // this frame must keep their contents. The pass always runs, so the image
    // ends up in the layout the descriptor set expects even with nothing drawn.
    vk_barrier(r->cmd, maps->image, VK_IMAGE_ASPECT_DEPTH_BIT,
               VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
               READERS, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
               VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
               maps->layers);
    // The light matrix of a distant cascade is texel snapped, so it only changes when
    // the camera has moved far enough, and a wall lamp never moves.
    const uint64_t ground = vk_terrain_signature(r);
    const bool may_wait = r->realtime && !r->side_view;
    ++maps->frame;
    uint32_t drawn = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t view = first_view + i;
        CasterTrace &now = draws.casts[view];
        now.exact ^= ground;
        const float slack = view < DAI_SHADOW_CASCADES ? UNSEEN_MOVE * 2.0f * setup.sun_half[view] / (float)maps->size : 0;
        const bool waits = may_wait && (maps->frame + i) % frames_between(view);
        if (maps->filled[i] && same_view(setup.viewproj[view], maps->last_viewproj[i]) &&
            (waits || vk_same_casters(maps->drawn[i], now, slack))) continue;
        // only here: many small moves have to add up to one that shows
        maps->last_viewproj[i] = setup.viewproj[view];
        maps->drawn[i] = std::move(now);
        maps->filled[i] = true;
        ++drawn;
        record_layer(r, *maps, i, draws, view);
    }
    vk_barrier(r->cmd, maps->image, VK_IMAGE_ASPECT_DEPTH_BIT,
               VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL,
               VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
               READERS, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
               maps->layers);
    return drawn;
}
