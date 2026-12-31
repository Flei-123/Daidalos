// The look laid over the finished picture: vignette, grain, chromatic
// aberration, scanlines, flash. One pass.
//
// The one structural rule here: with dai_postfx.enabled == 0 NOTHING in this
// file executes and no image it owns is touched, so the frame that reaches the
// readback buffer is the same frame, bit for bit, that reached it before this
// file existed. tests/test_postfx.cpp [1] holds that claim.

#include "rhi_vulkan_fullscreen.hpp"
#include "rhi_vulkan_pipeline.hpp"

#include <cmath>
#include <cstring>

namespace {

// Push constants for the post passes; the shaders name the fields themselves.
struct PostPush {
    float p0[4];
    float p1[4];
    float p2[4];
    float p3[4];
    float p4[4];
};

// White balance as one factor per channel. Divided by its own luma, so a warmer
// picture is not a brighter one.
void white_balance(float warmth, float tint, float gain[3]) {
    const float WARMTH_STOPS = 0.35f, TINT_STOPS = 0.2f;
    gain[0] = std::exp2(WARMTH_STOPS * warmth + 0.5f * TINT_STOPS * tint);
    gain[1] = std::exp2(-TINT_STOPS * tint);
    gain[2] = std::exp2(-WARMTH_STOPS * warmth + 0.5f * TINT_STOPS * tint);
    const float luma = 0.2126f * gain[0] + 0.7152f * gain[1] + 0.0722f * gain[2];
    for (int i = 0; i < 3; ++i) gain[i] /= luma;
}

}  // namespace

bool vk_post_init(dai_renderer *r) {
    // CLAMP_TO_EDGE, and the reason is written on post_sampler in the header:
    // a repeating sampler lets a filter wrap light around the screen.
    VkSamplerCreateInfo si{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK;
    if (vkCreateSampler(r->dev, &si, nullptr, &r->post_sampler) != VK_SUCCESS) return false;

    VkDescriptorSetLayoutBinding lb{};
    lb.binding = 0;
    lb.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    lb.descriptorCount = 1;
    lb.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo dlc{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    dlc.bindingCount = 1; dlc.pBindings = &lb;
    if (vkCreateDescriptorSetLayout(r->dev, &dlc, nullptr, &r->post_dsl) != VK_SUCCESS) return false;

    VkDescriptorPoolSize ps{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1 };
    VkDescriptorPoolCreateInfo dpc{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    dpc.maxSets = 1; dpc.poolSizeCount = 1; dpc.pPoolSizes = &ps;
    if (vkCreateDescriptorPool(r->dev, &dpc, nullptr, &r->post_pool) != VK_SUCCESS) return false;
    VkDescriptorSetAllocateInfo dsa{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    dsa.descriptorPool = r->post_pool; dsa.descriptorSetCount = 1; dsa.pSetLayouts = &r->post_dsl;
    if (vkAllocateDescriptorSets(r->dev, &dsa, &r->set_color) != VK_SUCCESS) return false;

    VkPushConstantRange pcr{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PostPush) };
    VkPipelineLayoutCreateInfo plci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    plci.setLayoutCount = 1; plci.pSetLayouts = &r->post_dsl;
    plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pcr;
    if (vkCreatePipelineLayout(r->dev, &plci, nullptr, &r->post_layout) != VK_SUCCESS) return false;

    // A renderer without post processing is still a working renderer, so a
    // missing post shader only leaves the chain unready.
    // No depth attachment, and always 1 sample: the chain runs on the RESOLVED
    // image.
    PipelineSpec s;
    s.vert = "post.vert.spv";
    s.layout = r->post_layout;
    s.depth_test = s.depth_write = false;
    s.depth = VK_FORMAT_UNDEFINED;
    s.color = DAI_DISPLAY_FORMAT;
    s.frag = "post_comp.frag.spv";
    return vk_build_pipeline(r, s, &r->pipe_post_comp);
}

bool vk_post_make_targets(dai_renderer *r) {
    // post_rt needs TRANSFER_SRC as well as COLOR_ATTACHMENT, because when the
    // chain is on this is the image the readback copies out of.
    if (!make_image(r, r->shown.width, r->shown.height, DAI_DISPLAY_FORMAT, VK_SAMPLE_COUNT_1_BIT,
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                    VK_IMAGE_USAGE_SAMPLED_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT, &r->post_rt, &r->post_rt_mem, &r->post_rt_view))
        return false;
    // The set is allocated once and REWRITTEN here. color_rt is recreated by
    // every resize too, so its set has to be rewritten with it or the
    // composite samples an image that was freed - the resize bug this function
    // exists for.
    vk_write_image_set(r, r->set_color, r->post_sampler, r->color_rt.view);
    return true;
}

void vk_post_free_targets(dai_renderer *r) {
    if (r->post_rt_view) vkDestroyImageView(r->dev, r->post_rt_view, nullptr);
    r->post_rt_view = VK_NULL_HANDLE;
    if (r->post_rt) { vkDestroyImage(r->dev, r->post_rt, nullptr); vkFreeMemory(r->dev, r->post_rt_mem, nullptr); }
    r->post_rt = VK_NULL_HANDLE;
    r->post_rt_mem = VK_NULL_HANDLE;
}

void vk_post_destroy(dai_renderer *r) {
    vk_post_free_targets(r);
    if (r->pipe_post_comp) vkDestroyPipeline(r->dev, r->pipe_post_comp, nullptr);
    r->pipe_post_comp = VK_NULL_HANDLE;
    if (r->post_layout) vkDestroyPipelineLayout(r->dev, r->post_layout, nullptr);
    r->post_layout = VK_NULL_HANDLE;
    if (r->post_pool) vkDestroyDescriptorPool(r->dev, r->post_pool, nullptr);
    r->post_pool = VK_NULL_HANDLE;
    r->set_color = VK_NULL_HANDLE;
    if (r->post_dsl) vkDestroyDescriptorSetLayout(r->dev, r->post_dsl, nullptr);
    r->post_dsl = VK_NULL_HANDLE;
    if (r->post_sampler) vkDestroySampler(r->dev, r->post_sampler, nullptr);
    r->post_sampler = VK_NULL_HANDLE;
    r->post_ready = false;
}

VkImage vk_post_record(dai_renderer *r) {
    const dai_postfx &fx = r->postfx;
    // The one early out that the whole "off by default" contract rests on: the
    // frame goes on being read back out of color_rt, and not a single command
    // from this file enters the buffer.
    r->post_used = false;
    if (!fx.enabled || !r->post_ready) return r->color_rt.image;
    r->post_used = true;

    // The scene has just been written as a colour attachment and is sampled
    // now.
    vk_barrier(r->cmd, r->color_rt.image, VK_IMAGE_ASPECT_COLOR_BIT,
               VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
               VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
               VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

    // ---- composite: color_rt -> post_rt ---------------------------
    vk_barrier(r->cmd, r->post_rt, VK_IMAGE_ASPECT_COLOR_BIT,
               VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
               VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, 0,
               VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);

    PostPush c{};
    c.p0[0] = fx.lids;
    c.p0[1] = fx.vignette;
    c.p0[2] = fx.grain;
    c.p0[3] = fx.aberration;
    c.p1[0] = fx.scanlines;
    // The counter goes to the shader as a float, so it is reduced modulo 4096
    // first: a float32 stops being able to represent consecutive integers at
    // 2^24, and a session left running would eventually freeze the grain on
    // one pattern. 4096 distinct patterns is more than the eye can follow and
    // keeps every value exact.
    c.p1[1] = (float)(fx.frame_index & 0xFFFu);
    c.p1[2] = fx.gamma;
    c.p1[3] = fx.lift;
    c.p2[0] = fx.flash_color[0];
    c.p2[1] = fx.flash_color[1];
    c.p2[2] = fx.flash_color[2];
    c.p2[3] = fx.flash_amount;
    c.p3[0] = 1.0f / (float)r->shown.width;
    c.p3[1] = 1.0f / (float)r->shown.height;
    c.p3[2] = fx.contrast;
    c.p3[3] = fx.saturation;
    white_balance(fx.warmth, fx.tint, c.p4);
    c.p4[3] = fx.split_tone;

    FullscreenPass pass;
    pass.target = r->post_rt_view;
    pass.area = { { 0, 0 }, r->shown };
    pass.pipe = r->pipe_post_comp;
    pass.layout = r->post_layout;
    pass.sets = &r->set_color; pass.set_count = 1;
    pass.push = &c; pass.push_size = sizeof(c);
    vk_fullscreen_pass(r, pass);

    vk_barrier(r->cmd, r->post_rt, VK_IMAGE_ASPECT_COLOR_BIT,
               VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
               VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
               VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);

    // color_rt is deliberately LEFT in SHADER_READ_ONLY. The next frame
    // re-acquires it from VK_IMAGE_LAYOUT_UNDEFINED (rhi_vulkan_frame.cpp, the
    // barrier before the main pass), which discards the contents - exactly
    // what a frame that clears its colour target wants - so transitioning it
    // back here would be a second barrier for a layout nobody reads.

    return r->post_rt;
}

VkImage vk_present_image(dai_renderer *r) {
    // post_used is set by the frame that ran, not derived from postfx.enabled
    // here: a host may switch the chain off AFTER a frame was drawn with it
    // on, and the picture waiting to be presented is still the processed one.
    return (r->post_used && r->post_rt) ? r->post_rt : r->color_rt.image;
}

extern "C" void dai_render_postfx(dai_renderer *r, const dai_postfx *fx) {
    if (!r) return;
    // NULL means off, which is the same state a zeroed struct describes - a
    // host tearing down an effect should not have to remember which fields to
    // clear.
    if (!fx) { r->postfx = dai_postfx{}; return; }
    r->postfx = *fx;
}
