// Which lamps get shadow maps this frame, and the cameras those are rendered with.
// Flashlights, wall lamps, headlights and fires all go through here.

#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_rays.hpp"

#include <algorithm>

namespace {

// set 0, see shaders/include/lighting.glsl and area_shadow.glsl
enum { BIND_LAMP_MAPS = 4, BIND_LAMP_DEPTH = 14 };

// Things nearer than this to the bulb belong to the lamp itself.
const float kNear = 0.05f;
// A single map cannot cover a wider cone; what lies outside stays unshadowed.
const float kWidestCone = 160.0f;
// An area lamp shines over half a sphere. Its shadows are soft, so they stand a
// coarser map, but the far side of the room should still be on it.
const float kAreaCone = 140.0f;

const float NO_MAP = -1.0f;         // GpuLight::shadow_map

// Texels the side of a cube shows beyond its edge, for the filter.
const float CUBE_MARGIN = 8.0f;

uint32_t map_size(const dai_renderer *r) { return (r->quality >= DAI_QUALITY_ULTRA ? 2048 : 1024) / (r->side_view ? SIDE_SHARE : 1); }
uint32_t spot_count(const dai_renderer *r) { return r->quality >= DAI_QUALITY_HIGH ? DAI_MAX_SPOT_SHADOWS : 2; }
uint32_t point_count(const dai_renderer *r) { return r->quality >= DAI_QUALITY_HIGH ? DAI_MAX_POINT_SHADOWS : 1; }

float distance_to_eye(const dai_renderer *r, const dai_light &l) {
    const float d[3] = { l.position.x - r->eye[0], l.position.y - r->eye[1], l.position.z - r->eye[2] };
    return sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

bool casts(const dai_light &l) { return l.type != DAI_LIGHT_POINT || l.shadow; }

// The nearest lamps whose light can be seen, in the order of the scene: a lamp that got
// another map each time the camera passes the next one would have to be drawn again.
std::vector<uint32_t> candidates(const dai_renderer *r, const Mat4 &camera) {
    const Frustum frustum(camera);
    std::vector<uint32_t> found;
    for (uint32_t i = 0; i < r->light_count; ++i) {
        const dai_light &l = r->light_list[i];
        if (!casts(l) || l.intensity <= 0.0f || l.range <= kNear) continue;
        if (r->view2_active || frustum.holds_sphere(l.position, l.range)) found.push_back(i);
    }
    std::stable_sort(found.begin(), found.end(), [&](uint32_t a, uint32_t b) {
        return distance_to_eye(r, r->light_list[a]) < distance_to_eye(r, r->light_list[b]);
    });
    uint32_t spots = spot_count(r), points = point_count(r);
    found.erase(std::remove_if(found.begin(), found.end(), [&](uint32_t i) {
        uint32_t &left = r->light_list[i].type == DAI_LIGHT_POINT ? points : spots;
        return left ? (--left, false) : true;
    }), found.end());
    std::sort(found.begin(), found.end());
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
    float up[3] = { 0, vertical ? 0.0f : 1.0f, vertical ? 1.0f : 0.0f }, right[3];
    if (area) vk_area_lamp_axes(l, r->lights[index].direction, right, up);
    out->viewproj[DAI_SHADOW_CASCADES + slot] =
        mat_mul(mat_perspective(fov, 1.0f, kNear, l.range), mat_look_at(pos, at, up));
    out->lamp_eye[slot] = { l.position, tanf(fov * 3.14159265f / 360.0f), (float)map_size(r) };
}

// Six cameras that see all around, in the order lamp_map() in lamps.glsl expects.
void fit_point(const dai_renderer *r, uint32_t index, uint32_t slot, ShadowSetup *out) {
    const dai_light &l = r->light_list[index];
    const float pos[3] = { l.position.x, l.position.y, l.position.z };
    const float tangent = 1.0f + 2.0f * CUBE_MARGIN / (float)map_size(r);
    const Mat4 lens = mat_perspective(atanf(tangent) * 360.0f / 3.14159265f, 1.0f, kNear, l.range);
    for (uint32_t side = 0; side < DAI_CUBE_SIDES; ++side) {
        const uint32_t axis = side / 2;
        float at[3] = { pos[0], pos[1], pos[2] };
        at[axis] += side % 2 ? -1.0f : 1.0f;
        const float up[3] = { 0, axis == 1 ? 0.0f : 1.0f, axis == 1 ? 1.0f : 0.0f };
        out->viewproj[DAI_SHADOW_CASCADES + slot + side] = mat_mul(lens, mat_look_at(pos, at, up));
        out->lamp_eye[slot + side] = { l.position, tangent, (float)map_size(r) };
    }
}

void write_descriptor(dai_renderer *r, uint32_t binding, VkSampler sampler, VkImageView view) {
    VkDescriptorImageInfo info{ sampler, view, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    w.dstSet = r->frame->dset; w.dstBinding = binding; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &info;
    vkUpdateDescriptorSets(r->dev, 1, &w, 0, nullptr);
}

// The same maps twice: once to compare with, once to read what stands there. A set needs
// an image even without a lamp that casts. Into the set of this frame alone: the GPU may
// still read the other one.
void bind_maps(dai_renderer *r) {
    const VkImageView view = r->lamps->image ? r->lamps->array : r->sun->array;
    write_descriptor(r, BIND_LAMP_MAPS, r->shadow_sampler, view);
    write_descriptor(r, BIND_LAMP_DEPTH, r->depth_sampler, view);
}

// A scene without point lamps never pays for the memory of their maps.
bool ensure_maps(dai_renderer *r, uint32_t used) {
    const ShadowMaps &have = *r->lamps;
    if (have.image && have.size == map_size(r) && have.layers >= used) return true;
    const uint32_t cubes = used > DAI_MAX_SPOT_SHADOWS ? used - DAI_MAX_SPOT_SHADOWS + DAI_CUBE_SIDES - 1 : 0;
    const uint32_t layers = DAI_MAX_SPOT_SHADOWS + cubes / DAI_CUBE_SIDES * DAI_CUBE_SIDES;
    vk_frames_wait(r);
    vk_shadow_maps_destroy(r, r->lamps);
    if (vk_shadow_maps_create(r, map_size(r), layers, r->lamps)) return true;
    vk_shadow_maps_destroy(r, r->lamps);
    return false;
}

void fit_lamps(dai_renderer *r, const Mat4 &camera, ShadowSetup *out) {
    for (GpuLight &l : r->lights) l.shadow_map = 0.0f;
    out->lamps = 0;
    if (!r->shadows || r->active.spot_shadows != DAI_EFFECT_ON) return;
    if (vk_rays_active(r))
        for (uint32_t i = 0; i < r->light_count; ++i)
            if (r->light_list[i].type == DAI_LIGHT_AREA) r->lights[i].shadow_map = NO_MAP;
    const std::vector<uint32_t> chosen = candidates(r, camera);
    for (uint32_t light : chosen) {
        const bool point = r->light_list[light].type == DAI_LIGHT_POINT;
        (point ? fit_point : fit_spot)(r, light, out->lamps, out);
        r->lights[light].shadow_map = (float)(out->lamps + 1);
        out->lamps += point ? DAI_CUBE_SIDES : 1;
    }
    if (!out->lamps || ensure_maps(r, out->lamps)) return;
    for (uint32_t light : chosen) r->lights[light].shadow_map = 0.0f;
    out->lamps = 0;
}

} // namespace

void vk_lamp_shadow_fit(dai_renderer *r, const Mat4 &camera, ShadowSetup *out) {
    r->lamps = r->side_view ? &r->side_lamp_maps[r->side_number % SIDE_SHADOW_SETS] : &r->lamp_maps;
    fit_lamps(r, camera, out);
    bind_maps(r);
}
