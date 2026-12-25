// Which spot lights get a shadow map this frame, and the camera each is
// rendered with. Flashlights, wall lamps and headlights all go through here.

#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_rays.hpp"

#include <algorithm>

namespace {

// set 0, see shaders/include/lighting.glsl and area_shadow.glsl
enum { BIND_SUN_MAPS = 1, BIND_SPOT_MAPS = 4, BIND_SPOT_DEPTH = 14 };

// Things nearer than this to the bulb belong to the lamp itself.
const float kNear = 0.05f;
// A single map cannot cover a wider cone; what lies outside stays unshadowed.
const float kWidestCone = 160.0f;
// An area lamp shines over half a sphere. Its shadows are soft, so they stand a
// coarser map, but the far side of the room should still be on it.
const float kAreaCone = 140.0f;

const float NO_MAP = -1.0f;         // GpuLight::shadow_map

uint32_t map_size(const dai_renderer *r) { return r->quality >= DAI_QUALITY_ULTRA ? 2048 : 1024; }
uint32_t map_count(const dai_renderer *r) { return r->quality >= DAI_QUALITY_HIGH ? DAI_MAX_SPOT_SHADOWS : 2; }

float distance_to_eye(const dai_renderer *r, const dai_light &l) {
    const float d[3] = { l.position.x - r->eye[0], l.position.y - r->eye[1], l.position.z - r->eye[2] };
    return sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

// Spots whose light can be seen, nearest first. The index breaks ties, so two
// lamps at the same distance never swap maps from frame to frame.
std::vector<uint32_t> candidates(const dai_renderer *r, const Mat4 &camera) {
    const Frustum frustum(camera);
    std::vector<uint32_t> found;
    for (uint32_t i = 0; i < r->light_count; ++i) {
        const dai_light &l = r->light_list[i];
        if (l.type == DAI_LIGHT_POINT || l.intensity <= 0.0f || l.range <= kNear) continue;
        if (r->view2_active || frustum.holds_sphere(l.position, l.range)) found.push_back(i);
    }
    std::stable_sort(found.begin(), found.end(), [&](uint32_t a, uint32_t b) {
        return distance_to_eye(r, r->light_list[a]) < distance_to_eye(r, r->light_list[b]);
    });
    if (found.size() > map_count(r)) found.resize(map_count(r));
    return found;
}

void fit_spot(const dai_renderer *r, uint32_t index, uint32_t slot, ShadowSetup *out) {
    const dai_light &l = r->light_list[index];
    const bool area = l.type == DAI_LIGHT_AREA;
    // one texel ring more than the cone, for the filter
    const float fov = area ? kAreaCone : fminf(2.0f * l.outer_deg + 2.0f, kWidestCone);
    const float pos[3] = { l.position.x, l.position.y, l.position.z };
    const float at[3] = { pos[0] + l.direction.x, pos[1] + l.direction.y, pos[2] + l.direction.z };
    const float length = sqrtf(l.direction.x * l.direction.x + l.direction.y * l.direction.y
                             + l.direction.z * l.direction.z);
    const bool vertical = fabsf(l.direction.y) > 0.98f * length;
    // the map of an area lamp lies like its rectangle: area_shadow.glsl blurs along both sides
    const float *lamp_up = r->lights[index].up;
    const float up[3] = { area ? lamp_up[0] : 0.0f, area ? lamp_up[1] : vertical ? 0.0f : 1.0f,
                          area ? lamp_up[2] : vertical ? 1.0f : 0.0f };
    out->viewproj[DAI_SHADOW_CASCADES + slot] =
        mat_mul(mat_perspective(fov, 1.0f, kNear, l.range), mat_look_at(pos, at, up));
    out->spot_texel[slot] = 2.0f * tanf(fov * 3.14159265f / 360.0f) / (float)map_size(r);
}

void write_descriptor(dai_renderer *r, uint32_t binding, VkSampler sampler, VkImageView view) {
    VkDescriptorImageInfo info{ sampler, view, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    w.dstBinding = binding; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &info;
    vk_frame_sets_write(r, &w, 1);
}

// The same maps twice: once to compare with, once to read what stands there.
void bind_spot_maps(dai_renderer *r, VkImageView view) {
    write_descriptor(r, BIND_SPOT_MAPS, r->shadow_sampler, view);
    write_descriptor(r, BIND_SPOT_DEPTH, r->depth_sampler, view);
}

bool ensure_maps(dai_renderer *r) {
    if (r->spot_maps.image && r->spot_maps.size == map_size(r)) return true;
    vk_frames_wait(r);
    vk_shadow_maps_destroy(r, &r->spot_maps);
    if (vk_shadow_maps_create(r, map_size(r), DAI_MAX_SPOT_SHADOWS, &r->spot_maps)) {
        bind_spot_maps(r, r->spot_maps.array);
        return true;
    }
    vk_shadow_maps_destroy(r, &r->spot_maps);
    vk_spot_shadow_unbind(r);
    return false;
}

} // namespace

void vk_sun_shadow_bind(dai_renderer *r) { write_descriptor(r, BIND_SUN_MAPS, r->shadow_sampler, r->sun_maps.array); }
void vk_spot_shadow_unbind(dai_renderer *r) { bind_spot_maps(r, r->sun_maps.array); }

void vk_spot_shadow_fit(dai_renderer *r, const Mat4 &camera, ShadowSetup *out) {
    for (GpuLight &l : r->lights) l.shadow_map = 0.0f;
    out->spots = 0;
    if (!r->shadows || r->active.spot_shadows != DAI_EFFECT_ON) return;
    if (vk_rays_active(r))
        for (uint32_t i = 0; i < r->light_count; ++i)
            if (r->light_list[i].type == DAI_LIGHT_AREA) r->lights[i].shadow_map = NO_MAP;
    const std::vector<uint32_t> chosen = candidates(r, camera);
    if (chosen.empty() || !ensure_maps(r)) return;
    for (uint32_t light : chosen) {
        fit_spot(r, light, out->spots, out);
        r->lights[light].shadow_map = (float)++out->spots;
    }
}
