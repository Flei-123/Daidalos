// Views on screens (dai_render_side_view): drawn like a frame, into a corner of the
// frame's own targets, then tone mapped into a picture that is developed for every
// display showing it (shaders/screen_picture.frag). A display that is in its own
// picture shows the one before, as one that is filmed does.

#include "rhi_vulkan_side_view.hpp"

#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_fullscreen.hpp"
#include "rhi_vulkan_held_view.hpp"
#include "rhi_vulkan_pipeline.hpp"

#include <algorithm>

namespace {

// Mirrors Push in shaders/screen_picture.frag.
struct DevelopPush {
    float used[4];
    float size[2];
    float white, white_light, brightness, tube, seconds, curve;
};

const VkFormat DISPLAY_LIGHT = VK_FORMAT_R16G16B16A16_SFLOAT;      // as rhi_vulkan_display.cpp makes them

} // namespace

struct dai_side_pass {
    Image picture;                      // in display colours, larger than the view or as large
    VkExtent2D room{};
    ScenePipeline *ui = nullptr;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline develop = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet sets[FRAMES_IN_FLIGHT] = {};

    // of the view being drawn
    const dai_side_view *view = nullptr;
    const dai_screen_look *screens = nullptr;
    uint32_t screen_count = 0;
    VkExtent2D drawn{};
};

namespace {

bool build_develop(dai_renderer *r, dai_side_pass *p) {
    VkPushConstantRange pcr{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(DevelopPush) };
    VkPipelineLayoutCreateInfo plci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    plci.setLayoutCount = 1; plci.pSetLayouts = &r->output_dsl;
    plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pcr;
    if (vkCreatePipelineLayout(r->dev, &plci, nullptr, &p->layout) != VK_SUCCESS) return false;
    PipelineSpec s;
    s.vert = "post.vert.spv"; s.frag = "screen_picture.frag.spv";
    s.layout = p->layout;
    s.depth_test = s.depth_write = false;
    s.depth = VK_FORMAT_UNDEFINED;
    s.color = DISPLAY_LIGHT;
    return vk_build_pipeline(r, s, &p->develop);
}

bool allocate_sets(dai_renderer *r, dai_side_pass *p) {
    const VkDescriptorPoolSize size{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * FRAMES_IN_FLIGHT };   // output_dsl has two
    VkDescriptorPoolCreateInfo pci{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    pci.maxSets = FRAMES_IN_FLIGHT; pci.poolSizeCount = 1; pci.pPoolSizes = &size;
    if (vkCreateDescriptorPool(r->dev, &pci, nullptr, &p->pool) != VK_SUCCESS) return false;
    const std::vector<VkDescriptorSetLayout> layouts(FRAMES_IN_FLIGHT, r->output_dsl);
    VkDescriptorSetAllocateInfo ai{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    ai.descriptorPool = p->pool; ai.descriptorSetCount = FRAMES_IN_FLIGHT; ai.pSetLayouts = layouts.data();
    return vkAllocateDescriptorSets(r->dev, &ai, p->sets) == VK_SUCCESS;
}

bool ensure_pass(dai_renderer *r) {
    if (r->side_pass) return true;
    dai_side_pass *p = r->side_pass = new dai_side_pass();
    p->ui = vk_create_ui_pipeline(r, true);
    if (p->ui && build_develop(r, p) && allocate_sets(r, p)) return true;
    vk_side_view_destroy(r);
    return false;
}

void free_picture(dai_renderer *r, dai_side_pass *p) {
    if (p->picture.view) vkDestroyImageView(r->dev, p->picture.view, nullptr);
    if (p->picture.image) vkDestroyImage(r->dev, p->picture.image, nullptr);
    if (p->picture.mem) vkFreeMemory(r->dev, p->picture.mem, nullptr);
    p->picture = Image{};
}

bool ensure_picture(dai_renderer *r, dai_side_pass *p) {
    if (p->picture.view && p->room.width >= p->drawn.width && p->room.height >= p->drawn.height) return true;
    vk_frames_wait(r);
    free_picture(r, p);
    p->room = { std::max(p->room.width, p->drawn.width), std::max(p->room.height, p->drawn.height) };
    return make_image(r, p->room.width, p->room.height, DAI_DISPLAY_FORMAT, VK_SAMPLE_COUNT_1_BIT,
                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                      &p->picture.image, &p->picture.mem, &p->picture.view);
}

// The size on the frame's targets: smaller than asked for if it has to be. In films and
// photos twice as large if nothing else smooths its edges; in a game that costs too much.
VkExtent2D fit(const dai_renderer *r, const dai_side_view &v) {
    const float share = std::min({ 1.0f, (float)r->width / (float)v.width, (float)r->height / (float)v.height });
    const VkExtent2D size{ std::max(1u, (uint32_t)((float)v.width * share)), std::max(1u, (uint32_t)((float)v.height * share)) };
    const bool smoothed = r->samples != VK_SAMPLE_COUNT_1_BIT || !v.scene;
    const bool twice = r->quality >= DAI_QUALITY_ULTRA && !smoothed && size.width * 2 <= r->width && size.height * 2 <= r->height;
    return twice ? VkExtent2D{ size.width * 2, size.height * 2 } : size;
}

// Over the tone mapped scene, or over the background alone.
void draw_overlay(dai_renderer *r, const dai_side_pass &p) {
    if (p.view->scene && !r->ui_vertex_count) return;
    vk_barrier(r->cmd, p.picture.image, VK_IMAGE_ASPECT_COLOR_BIT,
               p.view->scene ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
               VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
               VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
               VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
               VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo color{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    color.imageView = p.picture.view; color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = p.view->scene ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    const dai_vec3 &b = p.view->background;
    color.clearValue.color = { { b.x, b.y, b.z, 1.0f } };
    VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea = { { 0, 0 }, p.drawn };
    ri.layerCount = 1; ri.colorAttachmentCount = 1; ri.pColorAttachments = &color;
    vkCmdBeginRendering(r->cmd, &ri);
    vk_ui_draw(r, p.ui, p.drawn, { p.view->width, p.view->height });
    vkCmdEndRendering(r->cmd);
    vk_color_to_sampled(r, p.picture.image);
}

void develop(dai_renderer *r, const dai_side_pass &p, const dai_screen_look &look) {
    DisplayTarget target;
    if (!vk_display_draw_begin(r, look.display, &target)) return;
    const DevelopPush push{
        { (float)p.drawn.width / (float)p.room.width, (float)p.drawn.height / (float)p.room.height,
          (float)p.view->width, (float)p.view->height },
        { (float)target.width, (float)target.height }, target.white, target.white_light,
        look.brightness, std::min(std::max(look.tube, 0.0f), 1.0f), look.seconds, (float)r->active.tone_curve };
    FullscreenPass pass;
    pass.target = target.view;
    pass.area = { { 0, 0 }, { target.width, target.height } };
    pass.pipe = p.develop;
    pass.layout = p.layout;
    pass.sets = &p.sets[r->slot]; pass.set_count = 1;
    pass.push = &push; pass.push_size = sizeof(push);
    vk_fullscreen_pass(r, pass);
    vk_display_draw_end(r, look.display);
}

void develop_all(dai_renderer *r) {
    dai_side_pass &p = *r->side_pass;
    draw_overlay(r, p);
    vk_write_image_set(r, p.sets[r->slot], r->post_sampler, p.picture.view);
    vk_write_image_set(r, p.sets[r->slot], r->post_sampler, r->textures[0].view, 1);
    for (uint32_t i = 0; i < p.screen_count; ++i) develop(r, p, p.screens[i]);
    vk_timing_mark(r, "screens");
}

// An interface needs no scene: no shadows, no lights, nothing to sort.
dai_result draw_interface(dai_renderer *r) {
    vk_frame_next(r);
    vk_effects_prepare(r);
    vk_display_prepare(r);
    if (!vk_upload_host_state(r)) return DAI_ERR_OUT_OF_MEMORY;
    vk_frame_begin(r);
    vk_display_record(r);
    develop_all(r);
    return vk_frame_submit(r) ? DAI_OK : DAI_ERR_STATE;
}

void only_the_instances(dai_renderer *r, const dai_vec3 &background) {
    r->terrain = nullptr;
    r->scatters = nullptr;
    r->water_on = r->air_on = false;
    r->sky_enabled = 0;
    r->particle_count = 0;
    r->rain = r->fog_density = r->ground_fog = 0.0f;
    r->clear[0] = background.x; r->clear[1] = background.y; r->clear[2] = background.z;
}

dai_result draw_view(dai_renderer *r, const dai_side_view &v, const dai_render_instance *inst, uint32_t count) {
    const HeldView held(r);
    const VkExtent2D drawn = r->side_pass->drawn;
    r->world_clip[2] = (float)drawn.width;
    r->world_clip[3] = (float)drawn.height;
    if (!v.scene) return draw_interface(r);
    if (v.alone) only_the_instances(r, v.background);
    dai_result seen = dai_render_camera(r, v.eye, v.target, v.up, v.fov, v.nearest, v.farthest);
    if (seen == DAI_OK) seen = dai_render_lens_shift(r, v.shift_right, v.shift);
    return seen == DAI_OK ? dai_render_frame(r, inst, count) : seen;
}

} // namespace

bool vk_side_view_ensure(dai_renderer *r) { return ensure_pass(r); }

void vk_side_view_destroy(dai_renderer *r) {
    dai_side_pass *p = r->side_pass;
    if (!p) return;
    free_picture(r, p);
    vk_destroy_scene_pipeline(r, &p->ui);
    if (p->develop) vkDestroyPipeline(r->dev, p->develop, nullptr);
    if (p->layout) vkDestroyPipelineLayout(r->dev, p->layout, nullptr);
    if (p->pool) vkDestroyDescriptorPool(r->dev, p->pool, nullptr);
    delete p;
    r->side_pass = nullptr;
}

void vk_side_view_record(dai_renderer *r) {
    const Image *scene = vk_effects_record(r, MovingThings());
    vk_effects_finish(r);
    vk_tonemap_offscreen(r, LitPicture{ scene->view }, r->side_pass->picture, r->side_pass->drawn);
    vk_timing_mark(r, "screen picture");
    develop_all(r);
}

extern "C" dai_result dai_render_side_view(dai_renderer *r, const dai_side_view *view, const dai_render_instance *inst,
                                           uint32_t count, const dai_screen_look *screens, uint32_t screen_count) {
    if (!r || !view || !view->width || !view->height || !screens || !screen_count || (count && !inst)) return DAI_ERR_INVALID_ARG;
    if (!ensure_pass(r)) return DAI_ERR_STATE;
    dai_side_pass *p = r->side_pass;
    p->view = view;
    p->screens = screens;
    p->screen_count = screen_count;
    p->drawn = fit(r, *view);
    if (!ensure_picture(r, p)) return DAI_ERR_OUT_OF_MEMORY;
    r->side_view = true;
    r->side_number = view->number;
    r->side_lines = view->height;
    const dai_result result = draw_view(r, *view, inst, count);
    r->side_view = false;
    r->ui_vertex_count = 0;
    p->view = nullptr;
    p->screens = nullptr;
    return result;
}
