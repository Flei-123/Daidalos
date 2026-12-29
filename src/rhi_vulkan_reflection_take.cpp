// Daidalos - Vulkan backend: takes the pictures of the reflection probes. The
// renderer draws its own surroundings, six square frames per probe, copied into a
// cube and blurred level by level (rhi_vulkan_reflection_filter.cpp).

#include "rhi_vulkan_reflection_probes.hpp"
#include "rhi_vulkan_held_view.hpp"

#include <algorithm>

namespace {

// A probe sees the scene without overlays, particles, falling rain and effects; the
// lamps keep their shadows, or they would shine through walls in the mirror only.
void leave_out_effects(dai_renderer *r, const dai_effects &hosts) {
    r->particle_count = r->ui_vertex_count = 0;
    r->rain = 0;
    r->effects = dai_effects{};
    r->effects.enabled = hosts.enabled;
    r->effects.occlusion = DAI_OCCLUSION_OFF;
    r->effects.antialias = DAI_ANTIALIAS_OFF;
    r->effects.bloom = DAI_EFFECT_OFF;
    r->effects.light_shafts = DAI_EFFECT_OFF;
    r->effects.reflections = DAI_EFFECT_OFF;
    r->effects.spot_shadows = hosts.spot_shadows;
}

void look_along(dai_renderer *r, const dai_vec3 &from, uint32_t face) {
    static const dai_vec3 FORWARD[kCubeFaces] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 },
                                                  { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    static const dai_vec3 UP[kCubeFaces] = { { 0, 1, 0 }, { 0, 1, 0 }, { 0, 0, -1 },
                                             { 0, 0, 1 }, { 0, 1, 0 }, { 0, 1, 0 } };
    const dai_vec3 &f = FORWARD[face];
    const float NEAREST = 0.05f, FARTHEST = 100000.0f;  // a valley is in it, too; windows.h defines NEAR and FAR
    dai_render_camera(r, from, { from.x + f.x, from.y + f.y, from.z + f.z }, UP[face], 90.0f, NEAREST, FARTHEST);
}

// Cube faces are seen from outside the cube, so every one of them is the mirror
// image of what a camera in the middle takes.
void keep_face(dai_renderer *r, const ReflectionFilter &f, uint32_t face) {
    const int32_t size = (int32_t)f.size;
    VkImageBlit b{};
    b.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    b.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, face, 1 };
    b.srcOffsets[0] = { size, 0, 0 };
    b.srcOffsets[1] = { 0, size, 1 };
    b.dstOffsets[1] = { size, size, 1 };
    OutsideFrame commands(r);
    if (face == 0) vk_image_transition(r->cmd, f.raw.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    vk_image_transition(r->cmd, r->hdr.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    vkCmdBlitImage(r->cmd, r->hdr.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, f.raw.image, VK_IMAGE_LAYOUT_GENERAL,
                   1, &b, VK_FILTER_NEAREST);
    vk_image_transition(r->cmd, f.raw.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
}

dai_result draw_face(dai_renderer *r, const ReflectionTake &take, uint32_t cube, uint32_t face,
                     const dai_render_instance *inst, uint32_t inst_count) {
    look_along(r, take.probes[cube].center, face);
    r->reflection_probes->capturing = true;
    const dai_result drawn = dai_render_frame(r, inst, inst_count);
    r->reflection_probes->capturing = false;
    if (drawn != DAI_OK) return drawn;
    keep_face(r, take.filter, face);
    if (face + 1 < kCubeFaces) return DAI_OK;
    return vk_reflection_filter_run(r, take.filter, take.target->pictures, cube) ? DAI_OK : DAI_ERR_OUT_OF_MEMORY;
}

} // namespace

ReflectionTake *vk_reflection_take_begin(dai_probe_pictures *target, std::vector<dai_reflection_probe> probes,
                                         std::vector<uint32_t> wanted, int rounds) {
    ReflectionTake *take = new ReflectionTake();
    take->target = target;
    take->probes = std::move(probes);
    take->wanted = std::move(wanted);
    take->rounds = rounds;
    return take;
}

dai_result vk_reflection_take_face(dai_renderer *r, ReflectionTake *take, const dai_render_instance *inst,
                                   uint32_t inst_count) {
    const uint32_t size = take->target->size, width = r->width, height = r->height;
    const uint32_t per_round = (uint32_t)take->wanted.size() * kCubeFaces;
    const HeldView held(r);
    leave_out_effects(r, held.effects());
    // The faces are drawn into a corner of the frame's targets: rebuilding those twice
    // cost 15 ms in a running game. Only a smaller frame has to grow.
    dai_result result = dai_render_resize(r, std::max(width, size), std::max(height, size));
    r->world_clip[2] = r->world_clip[3] = (float)size;         // HeldView puts it back
    if (result == DAI_OK && !take->filter.size && !vk_reflection_filter_create(r, size, &take->filter))
        result = DAI_ERR_OUT_OF_MEMORY;
    if (result == DAI_OK)
        result = draw_face(r, *take, take->wanted[take->next % per_round / kCubeFaces], take->next % kCubeFaces,
                           inst, inst_count);
    // metal seen in metal needs the pictures of the round before
    if (result == DAI_OK && ++take->next % per_round == 0) take->target->count = (uint32_t)take->probes.size();
    dai_render_resize(r, width, height);
    r->have_frame = false;
    return result;
}

bool vk_reflection_take_done(const ReflectionTake *take) {
    return take->next >= (uint32_t)take->rounds * (uint32_t)take->wanted.size() * kCubeFaces;
}

void vk_reflection_take_destroy(dai_renderer *r, ReflectionTake *take) {
    vk_reflection_filter_destroy(r, &take->filter);
    delete take;
}
