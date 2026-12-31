#include "rhi_vulkan_resolution.hpp"

#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_fullscreen.hpp"
#include "rhi_vulkan_gather.hpp"
#include "rhi_vulkan_pipeline.hpp"

#include <algorithm>
#include <cmath>

namespace {

const float SHARES[] = { 1.0f, 0.87f, 0.77f, 0.67f, 0.59f, 0.5f };     // of the lines
const uint32_t STEPS = sizeof(SHARES) / sizeof(SHARES[0]);
const uint32_t INTEGRATED_BEGINS = 2;       // step: better soft for a second than a stutter
const float LEAST_LINES = 640.0f;           // fewer look like a different game
const float BUDGET_MS = 14.5f;              // of the 16.7 between two pictures of a usual screen
const float SPARE = 0.85f;                  // of it a finer step may take: what it costs is a guess
const uint32_t WINDOW = 24;                 // frames whose median counts
const uint32_t SETTLES = 6;                 // frames after a change that say nothing about it
const uint32_t PATIENCE = 5;                // windows with time to spare before it gets finer

float chosen_share(int resolution) {
    switch (resolution) {
    case DAI_RESOLUTION_85: return 0.85f;
    case DAI_RESOLUTION_75: return 0.75f;
    case DAI_RESOLUTION_67: return 0.67f;
    case DAI_RESOLUTION_50: return 0.5f;
    default: return 1.0f;
    }
}

bool learns(const dai_renderer *r) { return r->realtime && r->active.resolution == DAI_RESOLUTION_AUTO; }

// Rectangles of an editor and its lines are given in pixels of the picture, and a gathered
// frame is a film's: all of them want every pixel.
bool whole_picture(const dai_renderer *r) {
    return r->world_clip[2] <= 0.0f && !r->view2_active && !r->lines_count && !vk_gathers(r);
}

float cost_of(uint32_t step) { return SHARES[step] * SHARES[step]; }

// The finest step not finer than `from` that is expected to fit. Part of a frame costs the
// same at every size, so the guess is low going down (then it is asked again) and high going up.
uint32_t step_that_fits(uint32_t from, float ms, float budget) {
    uint32_t step = from;
    while (step + 1 < STEPS && ms * cost_of(step) / cost_of(from) > budget) ++step;
    return step;
}

void begin_overlays(dai_renderer *r) {
    VkRenderingAttachmentInfo color{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    color.imageView = r->color_rt.view; color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo info{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    info.renderArea = { { 0, 0 }, r->shown };
    info.layerCount = 1; info.colorAttachmentCount = 1; info.pColorAttachments = &color;
    vkCmdBeginRendering(r->cmd, &info);
}

// Pictures aside are drawn into a corner of the targets, which have to hold them.
VkExtent2D aside_extent(const dai_renderer *r) {
    return { std::max(r->width, (uint32_t)r->world_clip[2]), std::max(r->height, (uint32_t)r->world_clip[3]) };
}

} // namespace

VkExtent2D vk_scene_extent(const dai_renderer *r) {
    if (vk_picture_aside(r)) return aside_extent(r);
    if (!whole_picture(r)) return r->shown;
    const float lines = (float)r->shown.height, least = std::min(LEAST_LINES / lines, 1.0f);
    const float share = learns(r) ? std::max(SHARES[r->resolution.step], least) : chosen_share(r->active.resolution);
    if (share >= 1.0f) return r->shown;
    const auto part = [&](uint32_t whole) { return std::max((uint32_t)std::lround((float)whole * share), 1u); };
    return { part(r->shown.width), part(r->shown.height) };
}

void vk_resolution_learn(dai_renderer *r, double gpu_ms) {
    Resolution &now = r->resolution;
    if (!learns(r) || gpu_ms <= 0.0) return;
    if (now.settles) { --now.settles; return; }
    now.took.push_back((float)gpu_ms);
    if (now.took.size() < WINDOW) return;
    std::nth_element(now.took.begin(), now.took.begin() + WINDOW / 2, now.took.end());
    const float ms = now.took[WINDOW / 2];
    now.took.clear();
    const uint32_t before = now.step;
    const bool spare = before && ms * cost_of(before - 1) / cost_of(before) < BUDGET_MS * SPARE;
    now.spare = spare ? now.spare + 1 : 0;
    if (now.spare >= PATIENCE) now.step = before - 1;
    else now.step = step_that_fits(before, ms, BUDGET_MS);
    if (now.step == before) return;
    now.spare = 0;
    now.settles = SETTLES;
}

bool vk_magnify_ready(dai_renderer *r) {
    if (r->pipe_magnify) return true;
    if (!r->pipe_overlays && !(r->pipe_overlays = vk_create_ui_pipeline(r, true))) return false;
    PipelineSpec s;
    s.vert = "post.vert.spv"; s.frag = "upscale.frag.spv";
    s.layout = r->output_layout;
    s.depth_test = s.depth_write = false;
    s.depth = VK_FORMAT_UNDEFINED;
    s.color = DAI_DISPLAY_FORMAT;
    return vk_build_pipeline_now(r, s, &r->pipe_magnify);
}

void vk_magnify_record(dai_renderer *r, VkImageView picture) {
    const VkDescriptorSet set = r->output_set[r->slot][0];
    // the glow is in the picture already, but a driver reads every place of a set
    for (uint32_t binding : { 0u, 1u }) vk_write_image_set(r, set, r->output_sampler, picture, binding);
    const float step[2] = { (float)r->width / (float)r->shown.width, (float)r->height / (float)r->shown.height };
    FullscreenPass p;
    p.target = r->color_rt.view;
    p.area = { { 0, 0 }, r->shown };
    p.pipe = r->pipe_magnify;
    p.layout = r->output_layout;
    p.sets = &set; p.set_count = 1;
    p.push = step; p.push_size = sizeof(step);
    vk_color_to_target(r, r->color_rt.image);
    vk_fullscreen_pass(r, p);
    begin_overlays(r);
    vk_ui_draw(r, r->pipe_overlays, r->shown, r->shown);
    vkCmdEndRendering(r->cmd);
}

void vk_magnify_destroy(dai_renderer *r) {
    if (r->pipe_magnify) vkDestroyPipeline(r->dev, r->pipe_magnify, nullptr);
    r->pipe_magnify = VK_NULL_HANDLE;
    vk_destroy_scene_pipeline(r, &r->pipe_overlays);
}

extern "C" int dai_render_is_realtime(const dai_renderer *r) { return r && r->realtime; }

extern "C" void dai_render_realtime(dai_renderer *r, int on) {
    if (!r) return;
    r->realtime = on != 0;
    r->resolution = Resolution{};
    r->resolution.step = on && !r->discrete ? INTEGRATED_BEGINS : 0;
}
