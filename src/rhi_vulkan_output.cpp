// The output pass: the HDR scene becomes the displayed picture here and only
// here - exposure, tone curve and gamma (shaders/tonemap.frag). The overlays are
// drawn afterwards, so their colours reach the screen exactly as given.

#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_fullscreen.hpp"
#include "rhi_vulkan_pipeline.hpp"
#include "rhi_vulkan_resolution.hpp"
#include "tone_curve.hpp"

#include <cstdlib>

namespace {

struct TonemapPush {
    float exposure;
    float passthrough;   // 1 = show the values as they are: a finished picture, or
                         // the shadow debug view; 2 = and sharpen them
    float bloom;         // share of the glow in the picture
    float gathered;      // 1 = the scene is the sum of many frames
    float curve;         // dai_tone_curve
    float halation;
};

bool init_descriptors(dai_renderer *r) {
    VkSamplerCreateInfo si{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    si.magFilter = si.minFilter = VK_FILTER_NEAREST;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(r->dev, &si, nullptr, &r->output_sampler) != VK_SUCCESS) return false;
    VkDescriptorSetLayoutBinding b[2]{};
    for (uint32_t i = 0; i < 2; ++i)
        b[i] = { i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
    VkDescriptorSetLayoutCreateInfo dlc{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    dlc.bindingCount = 2; dlc.pBindings = b;
    if (vkCreateDescriptorSetLayout(r->dev, &dlc, nullptr, &r->output_dsl) != VK_SUCCESS) return false;
    VkDescriptorPoolSize ps{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4 * FRAMES_IN_FLIGHT };
    VkDescriptorPoolCreateInfo dpc{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    dpc.maxSets = 2 * FRAMES_IN_FLIGHT; dpc.poolSizeCount = 1; dpc.pPoolSizes = &ps;
    if (vkCreateDescriptorPool(r->dev, &dpc, nullptr, &r->output_pool) != VK_SUCCESS) return false;
    VkDescriptorSetAllocateInfo dsa{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    const std::vector<VkDescriptorSetLayout> layouts(dpc.maxSets, r->output_dsl);
    dsa.descriptorPool = r->output_pool; dsa.descriptorSetCount = dpc.maxSets; dsa.pSetLayouts = layouts.data();
    return vkAllocateDescriptorSets(r->dev, &dsa, r->output_set[0]) == VK_SUCCESS;
}

bool init_pipeline(dai_renderer *r) {
    VkPushConstantRange pcr{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(TonemapPush) };
    VkPipelineLayoutCreateInfo plci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    plci.setLayoutCount = 1; plci.pSetLayouts = &r->output_dsl;
    plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pcr;
    if (vkCreatePipelineLayout(r->dev, &plci, nullptr, &r->output_layout) != VK_SUCCESS) return false;
    PipelineSpec s;
    s.vert = "post.vert.spv"; s.frag = "tonemap.frag.spv";
    s.layout = r->output_layout;
    s.depth_test = s.depth_write = false;
    s.color = DAI_DISPLAY_FORMAT;
    r->pipe_tonemap = vk_create_scene_pipeline(r, s, SCENE_RAYS);
    if (!r->pipe_tonemap) return false;
    s.depth = VK_FORMAT_UNDEFINED;
    if (!vk_build_pipeline(r, s, &r->pipe_tonemap_offscreen[0])) return false;
    s.pass = SCENE_RAYS;
    return vk_build_pipeline(r, s, &r->pipe_tonemap_offscreen[1]);
}

void begin_output_pass(dai_renderer *r) {
    bool msaa = r->samples != VK_SAMPLE_COUNT_1_BIT;
    for (VkImage img : { r->color_rt.image, r->color_ms.image })
        if (img)
            vk_barrier(r->cmd, img, VK_IMAGE_ASPECT_COLOR_BIT,
                       VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                       VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0,
                       VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    vk_barrier(r->cmd, r->depth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
               VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
               VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
               VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT,
               VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);

    VkRenderingAttachmentInfo ca{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    ca.imageView = msaa ? r->color_ms.view : r->color_rt.view;
    ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    ca.storeOp = msaa ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
    ca.clearValue.color = { { r->clear[0], r->clear[1], r->clear[2], 1.0f } };
    if (msaa) {
        ca.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
        ca.resolveImageView = r->color_rt.view;
        ca.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }
    VkRenderingAttachmentInfo da{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    da.imageView = r->depth.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = r->lines_count ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    da.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;

    VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea = { { 0, 0 }, { r->width, r->height } };
    ri.layerCount = 1; ri.colorAttachmentCount = 1; ri.pColorAttachments = &ca;
    ri.pDepthAttachment = &da;
    vkCmdBeginRendering(r->cmd, &ri);
}

TonemapPush tonemap_push(const dai_renderer *r, const LitPicture &lit) {
    // Of the light that reaches a lens, only a few percent are scattered.
    const float kScattered = 0.045f;
    const float bloom = lit.bloom ? fminf(r->active.bloom_strength * kScattered, 1.0f) : 0.0f;
    return { r->exposure, (r->shadows && std::getenv("DAI_DEBUG_SHADOW")) ? 1.0f : 0.0f, bloom,
             lit.gathered ? 1.0f : 0.0f, (float)r->active.tone_curve, r->active.halation };
}

void write_sources(dai_renderer *r, VkDescriptorSet set, const LitPicture &lit) {
    vk_write_image_set(r, set, r->output_sampler, lit.scene);
    vk_write_image_set(r, set, r->post_sampler, lit.bloom ? lit.bloom : r->textures[0].view, 1);
}

// Only the world rectangles are tone mapped; the rest keeps the clear colour.
void draw_scene(dai_renderer *r, const TonemapPush &push) {
    if (!vk_bind_scene_pipeline(r, r->pipe_tonemap)) return;
    vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->output_layout, 0, 1,
                            &r->output_set[r->slot][0], 0, nullptr);
    vkCmdPushConstants(r->cmd, r->output_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
    for (int view = 0; view < vk_view_count(r); ++view)
        if (vk_set_view_rect(r, view)) vkCmdDraw(r->cmd, 3, 1, 0, 0);
}

// Editor grid and debug geometry: depth tested against the scene, view 0 only.
void draw_lines(dai_renderer *r) {
    if (!r->lines_count || !vk_set_view_rect(r, 0)) return;
    if (!vk_bind_scene_pipeline(r, r->pipe_lines)) return;
    uint32_t dyn0 = 0;
    vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 0, 1, &r->frame->dset, 1, &dyn0);
    MaterialPush pc{};
    std::memcpy(pc.base_color, r->lines_color, sizeof(pc.base_color));
    vkCmdPushConstants(r->cmd, r->layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                       0, sizeof(MaterialPush), &pc);
    VkDeviceSize loff = 0;
    vkCmdBindVertexBuffers(r->cmd, 0, 1, &r->frame->lines.buf, &loff);
    vkCmdDraw(r->cmd, r->lines_count, 1, 0, 0);
}

} // namespace

VkFormat vk_pick_hdr_format(VkPhysicalDevice phys) {
    // 32 bits per pixel, so HDR costs no more bandwidth than LDR did - which is
    // what integrated graphics is short of. Rendering to it is optional in the
    // spec, hence the fallback.
    const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT |
                                      VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    VkFormatProperties p;
    vkGetPhysicalDeviceFormatProperties(phys, VK_FORMAT_B10G11R11_UFLOAT_PACK32, &p);
    return (p.optimalTilingFeatures & need) == need ? VK_FORMAT_B10G11R11_UFLOAT_PACK32
                                                    : VK_FORMAT_R16G16B16A16_SFLOAT;
}

void vk_display_to_scene(const dai_renderer *r, const float display[3], float scene[3]) {
    daitone::light_of_display(r->active.tone_curve, display, scene);
    for (int i = 0; i < 3; ++i) scene[i] /= r->exposure;
}

// Screen space, no depth, one batch per texture, over the full picture: a panel
// may cover the scene, the scene may not cover a panel.
void vk_ui_draw(dai_renderer *r, ScenePipeline *pipe, VkExtent2D area, VkExtent2D units) {
    if (!r->ui_vertex_count) return;
    vk_set_full_viewport(r->cmd, area.width, area.height);
    if (!vk_bind_scene_pipeline(r, pipe)) return;
    MaterialPush pc{};
    pc.base_color[0] = (float)units.width;
    pc.base_color[1] = (float)units.height;
    vkCmdPushConstants(r->cmd, r->layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                       0, sizeof(MaterialPush), &pc);
    VkDeviceSize uoff = 0;
    vkCmdBindVertexBuffers(r->cmd, 0, 1, &r->frame->ui_verts.buf, &uoff);
    uint32_t first = 0;
    for (size_t i = 0; i < r->ui_batch_counts.size(); ++i) {
        // The UI names a TEXTURE, not a material: a font atlas belongs to no
        // material, and looking one up by material drew text as white boxes.
        VkDescriptorSet set = vk_texture_set(r, r->ui_batch_textures[i]);
        if (set != VK_NULL_HANDLE) {
            vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 1, 1, &set, 0, nullptr);
            vkCmdDraw(r->cmd, r->ui_batch_counts[i], 1, first, 0);
        }
        first += r->ui_batch_counts[i];
    }
}

bool vk_output_init(dai_renderer *r) { return init_descriptors(r) && init_pipeline(r); }

void vk_output_record(dai_renderer *r, const LitPicture &lit, SourceState state) {
    if (vk_magnifies(r)) {          // always smoothed, so tone mapped (vk_effects_prepare)
        vk_magnify_record(r, lit.scene);
        return;
    }
    write_sources(r, r->output_set[r->slot][0], lit);
    TonemapPush push = tonemap_push(r, lit);
    if (state != SourceState::Linear) push.passthrough = state == SourceState::Averaged ? 2.0f : 1.0f;
    begin_output_pass(r);
    draw_scene(r, push);
    draw_lines(r);
    vk_ui_draw(r, r->pipe_ui, { r->width, r->height }, { r->width, r->height });
    vkCmdEndRendering(r->cmd);
}

void vk_tonemap_offscreen(dai_renderer *r, const LitPicture &lit, const Image &target, VkExtent2D area) {
    write_sources(r, r->output_set[r->slot][1], lit);
    const TonemapPush push = tonemap_push(r, lit);
    FullscreenPass p;
    p.target = target.view;
    p.area = { { 0, 0 }, area };
    p.pipe = r->pipe_tonemap_offscreen[r->scene_pass & SCENE_RAYS ? 1 : 0];
    p.layout = r->output_layout;
    p.sets = &r->output_set[r->slot][1]; p.set_count = 1;
    p.push = &push; p.push_size = sizeof(push);
    vk_color_to_target(r, target.image);
    vk_fullscreen_pass(r, p);
    vk_color_to_sampled(r, target.image);
}

void vk_output_destroy(dai_renderer *r) {
    vk_destroy_scene_pipeline(r, &r->pipe_tonemap);
    for (VkPipeline p : r->pipe_tonemap_offscreen)
        if (p) vkDestroyPipeline(r->dev, p, nullptr);
    if (r->output_layout) vkDestroyPipelineLayout(r->dev, r->output_layout, nullptr);
    if (r->output_pool) vkDestroyDescriptorPool(r->dev, r->output_pool, nullptr);
    if (r->output_dsl) vkDestroyDescriptorSetLayout(r->dev, r->output_dsl, nullptr);
    if (r->output_sampler) vkDestroySampler(r->dev, r->output_sampler, nullptr);
}
