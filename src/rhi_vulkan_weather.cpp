// Rain: which surfaces it reaches, and the drops in the air. The shading of wet
// surfaces is shaders/include/wet.glsl.

#include "dai_weather.h"
#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_pipeline.hpp"

#include <algorithm>

namespace {

const uint32_t kCoverSize = 1024;
const float kCoverRadius = 28.0f;       // metres around the camera
const float kCoverHeight = 60.0f;       // above and below it
const float kCoverStep = 4.0f;          // the picture is only taken again after so many metres
const uint32_t kDropsInDownpour = 9000;

void write_cover(dai_renderer *r, VkImageView view) {
    const VkDescriptorImageInfo info{ r->shadow_sampler, view, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    w.dstSet = r->dset; w.dstBinding = 12; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &info;
    vkUpdateDescriptorSets(r->dev, 1, &w, 0, nullptr);
}

bool ensure_cover(dai_renderer *r) {
    if (r->rain_cover.image) return true;
    if (!vk_shadow_maps_create(r, kCoverSize, 1, &r->rain_cover)) {
        vk_shadow_maps_destroy(r, &r->rain_cover);
        return false;
    }
    write_cover(r, r->rain_cover.array);
    return true;
}

float in_steps(float v) { return floorf(v / kCoverStep + 0.5f) * kCoverStep; }

} // namespace

bool vk_weather_init(dai_renderer *r) {
    write_cover(r, r->sun_maps.array);      // a set needs an image even in dry weather
    PipelineSpec s;
    s.vert = "rain.vert.spv"; s.frag = "rain.frag.spv";
    s.layout = r->layout;
    s.depth_write = false;
    s.blend = Blend::Premultiplied;
    s.color = r->hdr_format;
    s.samples = r->samples;
    r->pipe_rain = vk_create_scene_pipeline(r, s, SCENE_SURFACE);
    return r->pipe_rain != nullptr;
}

void vk_weather_destroy(dai_renderer *r) {
    vk_destroy_scene_pipeline(r, &r->pipe_rain);
    vk_shadow_maps_destroy(r, &r->rain_cover);
}

void vk_rain_cover_fit(dai_renderer *r, ShadowSetup *out) {
    out->rain = (r->wetness > 0.0f || r->rain > 0.0f) && ensure_cover(r);
    if (!out->rain) return;
    const float at[3] = { in_steps(r->eye[0]), in_steps(r->eye[1]), in_steps(r->eye[2]) };
    const float above[3] = { at[0], at[1] + kCoverHeight, at[2] };
    const float north[3] = { 0, 0, 1 };
    out->viewproj[DAI_RAIN_VIEW] = mat_mul(mat_ortho(-kCoverRadius, kCoverRadius, -kCoverRadius, kCoverRadius,
                                                     0.0f, 2.0f * kCoverHeight), mat_look_at(above, at, north));
}

void vk_rain_draw(dai_renderer *r) {
    const uint32_t drops = (uint32_t)(r->rain * (float)kDropsInDownpour);
    if (!drops || !vk_bind_scene_pipeline(r, r->pipe_rain)) return;
    vkCmdDraw(r->cmd, drops * 6, 1, 0, 0);
}

extern "C" void dai_render_weather(dai_renderer *r, const dai_weather *weather) {
    if (!r) return;
    const dai_weather w = weather ? *weather : dai_weather{};
    r->wetness = std::min(std::max(w.wetness, 0.0f), 1.0f);
    r->rain = std::min(std::max(w.rain, 0.0f), 1.0f);
    // a float keeps the drops apart for about an hour; nobody sees the jump
    r->rain_seconds = fmodf(w.seconds, 3600.0f);
}
