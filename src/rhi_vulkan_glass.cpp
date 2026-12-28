#include "rhi_vulkan_glass.hpp"

#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_image.hpp"

#include <algorithm>

namespace {

enum { BEHIND, BEHIND_DEPTH, BINDINGS };    // shaders/include/behind_glass.glsl
enum { WITHOUT, WITH, KINDS };              // pictures

const uint32_t LEVELS = 6;      // the blurriest shows a pixel of the smallest as 32

const VkPipelineStageFlags2 COPY = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
const VkPipelineStageFlags2 DRAWS_COLOR = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
const VkPipelineStageFlags2 DRAWS_DEPTH = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
const VkAccessFlags2 COLOR_ACCESS = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
const VkAccessFlags2 DEPTH_ACCESS = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

} // namespace

struct dai_glass_pass {
    Image scene, depth;
    uint32_t levels = 1;
    bool can_blur = false;      // the GPU halves pictures of this format
    bool blurs = false;         // some glass of this frame is rough
    VkSampler sampler = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet sets[FRAMES_IN_FLIGHT][KINDS] = {};
};

namespace {

bool multisampled(const dai_renderer *r) { return r->samples != VK_SAMPLE_COUNT_1_BIT; }

bool create_layout(dai_renderer *r) {
    VkDescriptorSetLayoutBinding b[BINDINGS]{};
    for (uint32_t i = 0; i < BINDINGS; ++i)
        b[i] = { i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
    VkDescriptorSetLayoutCreateInfo li{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    li.bindingCount = BINDINGS; li.pBindings = b;
    return vkCreateDescriptorSetLayout(r->dev, &li, nullptr, &r->behind_dsl) == VK_SUCCESS;
}

bool create_sets(dai_renderer *r, dai_glass_pass *g) {
    const uint32_t count = FRAMES_IN_FLIGHT * KINDS;
    const VkDescriptorPoolSize size{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, BINDINGS * count };
    VkDescriptorPoolCreateInfo pi{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    pi.maxSets = count; pi.poolSizeCount = 1; pi.pPoolSizes = &size;
    if (vkCreateDescriptorPool(r->dev, &pi, nullptr, &g->pool) != VK_SUCCESS) return false;
    const std::vector<VkDescriptorSetLayout> layouts(count, r->behind_dsl);
    VkDescriptorSetAllocateInfo ai{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    ai.descriptorPool = g->pool; ai.descriptorSetCount = count; ai.pSetLayouts = layouts.data();
    return vkAllocateDescriptorSets(r->dev, &ai, g->sets[0]) == VK_SUCCESS;
}

bool format_halves(const dai_renderer *r) {
    const VkFormatFeatureFlags needed = VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT |
                                        VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    VkFormatProperties has;
    vkGetPhysicalDeviceFormatProperties(r->phys, r->hdr_format, &has);
    return (has.optimalTilingFeatures & needed) == needed;
}

bool ensure_scene(dai_renderer *r, dai_glass_pass *g) {
    if (g->scene.image) return true;
    ImageSpec spec;
    spec.format = r->hdr_format;
    spec.width = r->width; spec.height = r->height;
    if (g->can_blur)
        while (spec.mips < LEVELS && (std::min(r->width, r->height) >> spec.mips) > 0) ++spec.mips;
    spec.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    g->levels = spec.mips;
    return vk_image_create(r, spec, &g->scene);
}

bool ensure_depth(dai_renderer *r, dai_glass_pass *g) {
    if (g->depth.image) return true;
    return make_image(r, r->width, r->height, VK_FORMAT_D32_SFLOAT, VK_SAMPLE_COUNT_1_BIT,
                      VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                      VK_IMAGE_ASPECT_DEPTH_BIT, &g->depth.image, &g->depth.mem, &g->depth.view);
}

void write_set(dai_renderer *r, int kind, VkImageView scene, VkImageView depth) {
    const dai_glass_pass *g = r->glass;
    VkImageView views[BINDINGS] = { scene, depth };
    VkDescriptorImageInfo info[BINDINGS];
    VkWriteDescriptorSet w[BINDINGS]{};
    for (uint32_t i = 0; i < BINDINGS; ++i) {
        // depth is measured, not a picture: between two surfaces there is none
        info[i] = { i == BEHIND_DEPTH ? r->depth_sampler : g->sampler, views[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        w[i] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        w[i].dstSet = g->sets[r->slot][kind]; w[i].dstBinding = i; w[i].descriptorCount = 1;
        w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[i].pImageInfo = &info[i];
    }
    vkUpdateDescriptorSets(r->dev, BINDINGS, w, 0, nullptr);
}

void copy_area(dai_renderer *r, VkImage from, VkImage to, VkImageAspectFlags aspect, const VkRect2D &area) {
    VkImageCopy c{};
    c.srcSubresource = c.dstSubresource = { aspect, 0, 0, 1 };
    c.srcOffset = c.dstOffset = { area.offset.x, area.offset.y, 0 };
    c.extent = { area.extent.width, area.extent.height, 1 };
    vkCmdCopyImage(r->cmd, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
}

// Each level half of the one before. Leaves all but the last as a source.
void halve(dai_renderer *r, const dai_glass_pass &g) {
    int32_t w = (int32_t)r->width, h = (int32_t)r->height;
    for (uint32_t level = 1; level < g.levels; ++level) {
        vk_mip_barrier(r->cmd, g.scene.image, level - 1, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, COPY, VK_ACCESS_2_TRANSFER_WRITE_BIT, COPY, VK_ACCESS_2_TRANSFER_READ_BIT);
        const int32_t half_w = std::max(w / 2, 1), half_h = std::max(h / 2, 1);
        VkImageBlit blit{};
        blit.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, 1 };
        blit.srcOffsets[1] = { w, h, 1 };
        blit.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1 };
        blit.dstOffsets[1] = { half_w, half_h, 1 };
        vkCmdBlitImage(r->cmd, g.scene.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, g.scene.image,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
        w = half_w; h = half_h;
    }
}

void levels_to_sampled(dai_renderer *r, const dai_glass_pass &g) {
    const VkImageLayout sampled = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    const uint32_t sources = g.blurs ? g.levels - 1 : 0;
    if (sources)
        vk_mip_barrier(r->cmd, g.scene.image, 0, sources, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, sampled, COPY,
                       VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    vk_mip_barrier(r->cmd, g.scene.image, sources, g.levels - sources, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, sampled, COPY,
                   VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

// Outside of `changed` the last picture is still right, so it is kept.
void take_color(dai_renderer *r, bool first, const VkRect2D &changed) {
    const dai_glass_pass &g = *r->glass;
    const VkImageAspectFlags color = VK_IMAGE_ASPECT_COLOR_BIT;
    const VkImageLayout attached = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, source = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    vk_barrier(r->cmd, r->hdr.image, color, attached, source, DRAWS_COLOR, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
               COPY, VK_ACCESS_2_TRANSFER_READ_BIT);
    vk_mip_barrier(r->cmd, g.scene.image, 0, g.levels, first ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0, COPY, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    copy_area(r, r->hdr.image, g.scene.image, color, changed);
    if (g.blurs) halve(r, g);
    levels_to_sampled(r, g);
    vk_barrier(r->cmd, r->hdr.image, color, source, attached, COPY, VK_ACCESS_2_TRANSFER_READ_BIT, DRAWS_COLOR, COLOR_ACCESS);
    if (r->hdr_ms.image)
        vk_barrier(r->cmd, r->hdr_ms.image, color, attached, attached, DRAWS_COLOR, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                   DRAWS_COLOR, COLOR_ACCESS);
}

void own_depth_ready(dai_renderer *r, VkImageLayout from, VkPipelineStageFlags2 written_by, VkAccessFlags2 how) {
    vk_barrier(r->cmd, vk_glass_own_depth(r).image, VK_IMAGE_ASPECT_DEPTH_BIT, from, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
               written_by, how, DRAWS_DEPTH, DEPTH_ACCESS);
}

// The depth of what is solid becomes readable, and the glass gets one of its own.
void take_depth(dai_renderer *r) {
    const VkImageAspectFlags aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
    const VkImageLayout attached = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, sampled = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    const VkImage solid = vk_glass_solid_depth(r).image;
    if (multisampled(r)) {
        // resolved by the colour output stage; the glass goes on with the samples
        vk_barrier(r->cmd, solid, aspect, attached, sampled, DRAWS_COLOR, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                   VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        own_depth_ready(r, attached, DRAWS_DEPTH, DEPTH_ACCESS);
        return;
    }
    const VkImage own = r->glass->depth.image;
    vk_barrier(r->cmd, solid, aspect, attached, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, DRAWS_DEPTH, DEPTH_ACCESS,
               COPY, VK_ACCESS_2_TRANSFER_READ_BIT);
    vk_barrier(r->cmd, own, aspect, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, DRAWS_DEPTH, 0,
               COPY, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    copy_area(r, solid, own, aspect, { { 0, 0 }, { r->width, r->height } });
    vk_barrier(r->cmd, solid, aspect, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, sampled, COPY, VK_ACCESS_2_TRANSFER_READ_BIT,
               VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    own_depth_ready(r, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, COPY, VK_ACCESS_2_TRANSFER_WRITE_BIT);
}

bool is_rough(const dai_renderer *r, const DrawRange &g) {
    return g.bends && r->materials[g.material].p.scalars[1] > CLEAR_ROUGHNESS;
}

} // namespace

bool vk_glass_init(dai_renderer *r) {
    dai_glass_pass *g = r->glass = new dai_glass_pass();
    g->can_blur = format_halves(r);
    g->sampler = vk_smooth_sampler(r);
    return g->sampler && create_layout(r) && create_sets(r, g);
}

bool vk_glass_prepare(dai_renderer *r, DrawList *draws) {
    dai_glass_pass *g = r->glass;
    const VkImageView nothing = r->textures[0].view;
    write_set(r, WITHOUT, nothing, nothing);
    if (std::none_of(draws->glass.begin(), draws->glass.end(), [](const DrawRange &d) { return d.bends; })) return true;
    if (!ensure_scene(r, g) || !ensure_depth(r, g)) {
        vk_glass_free_targets(r);
        for (DrawRange &d : draws->glass) d.bends = d.new_picture = false;
        return false;
    }
    g->blurs = g->levels > 1 && std::any_of(draws->glass.begin(), draws->glass.end(), [r](const DrawRange &d) { return is_rough(r, d); });
    write_set(r, WITH, g->scene.view, vk_glass_solid_depth(r).view);
    return true;
}

void vk_glass_bind(dai_renderer *r, bool pictures) {
    vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 3, 1,
                            &r->glass->sets[r->slot][pictures ? WITH : WITHOUT], 0, nullptr);
}

void vk_glass_take_picture(dai_renderer *r, bool first, const VkRect2D &changed) {
    take_color(r, first, changed);
    if (first) take_depth(r);
    else own_depth_ready(r, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, DRAWS_DEPTH, DEPTH_ACCESS);
}

void vk_glass_finish(dai_renderer *r) {
    vk_barrier(r->cmd, vk_glass_solid_depth(r).image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
               VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
               VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, DRAWS_DEPTH, DEPTH_ACCESS);
}

const Image &vk_glass_solid_depth(const dai_renderer *r) {
    if (!multisampled(r)) return r->depth;
    return vk_effects_need_depth(r) ? r->scene_effects->depth : r->glass->depth;
}

const Image &vk_glass_own_depth(const dai_renderer *r) { return multisampled(r) ? r->depth : r->glass->depth; }

void vk_glass_free_targets(dai_renderer *r) {
    if (!r->glass) return;
    vk_image_destroy(r, &r->glass->scene);
    vk_image_destroy(r, &r->glass->depth);
}

void vk_glass_destroy(dai_renderer *r) {
    dai_glass_pass *g = r->glass;
    if (!g) return;
    vk_glass_free_targets(r);
    if (g->sampler) vkDestroySampler(r->dev, g->sampler, nullptr);
    if (g->pool) vkDestroyDescriptorPool(r->dev, g->pool, nullptr);
    if (r->behind_dsl) vkDestroyDescriptorSetLayout(r->dev, r->behind_dsl, nullptr);
    delete g;
    r->glass = nullptr;
}
