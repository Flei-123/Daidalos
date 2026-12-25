// Lamps with a surface (shaders/include/area_lamps.glsl): the table that turns a
// GGX highlight into an integral over their rectangle, and the rectangle itself.

#include "half_float.hpp"
#include "rhi_vulkan_image.hpp"

#include <algorithm>
#include <cstring>

namespace {

enum { BIND_TABLE = 13 };       // set 0, see area_lamps.glsl
const uint32_t TABLE_SIZE = 64;

const uint16_t kTable[] = {
#include "../thirdparty/ltc/ggx_table.inc"
};
static_assert(sizeof(kTable) == TABLE_SIZE * TABLE_SIZE * 2 * 4 * sizeof(uint16_t), "two layers of four half floats");

// A level axis across `d`, which area_lamp() in area_lamps.glsl derives the same way.
void level_axis(const float d[3], float level[3]) {
    const float upright[3] = { 0, 1, 0 }, ahead[3] = { 0, 0, 1 };
    v_cross(fabsf(d[1]) > 0.98f ? ahead : upright, d, level);
    v_norm(level);
}

} // namespace

void vk_area_lamp_axes(const dai_light &l, const float d[3], float right[3], float up[3]) {
    const float wanted[3] = { l.right.x, l.right.y, l.right.z }, along = v_dot(wanted, d);
    for (int i = 0; i < 3; ++i) right[i] = wanted[i] - along * d[i];
    if (v_dot(right, right) < 1e-8f) level_axis(d, right);      // none given that is of use
    v_norm(right);
    v_cross(right, d, up);
}

void vk_area_lamp_pack(const dai_light &l, GpuLight *g) {
    float right[3], up[3], level[3], beside[3];
    vk_area_lamp_axes(l, g->direction, right, up);
    level_axis(g->direction, level);
    v_cross(g->direction, level, beside);
    g->cone_scale = atan2f(v_dot(right, beside), v_dot(right, level));
    const uint32_t size = half_float(0.5f * fmaxf(l.width, 1e-3f))
                        | (uint32_t)half_float(0.5f * fmaxf(l.height, 1e-3f)) << 16;
    std::memcpy(&g->cos_outer, &size, sizeof(size));
    if (l.unmirrored) g->type += 1.0f;
}

struct dai_area_lamps {
    Image table;
    VkSampler sampler = VK_NULL_HANDLE;
};

bool vk_area_lamps_init(dai_renderer *r) {
    dai_area_lamps *a = r->area_lamps = new dai_area_lamps();
    ImageSpec spec;
    spec.type = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    spec.format = VK_FORMAT_R16G16B16A16_SFLOAT;
    spec.width = spec.height = TABLE_SIZE;
    spec.layers = 2;
    a->sampler = vk_smooth_sampler(r);
    if (!a->sampler || !vk_image_create(r, spec, &a->table) || !vk_image_fill(r, spec, a->table, kTable, sizeof(kTable)))
        return false;
    const VkDescriptorImageInfo image{ a->sampler, a->table.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    w.dstBinding = BIND_TABLE; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = &image;
    vk_frame_sets_write(r, &w, 1);
    return true;
}

bool vk_area_lamps_active(const dai_renderer *r) {
    return std::any_of(r->light_list.begin(), r->light_list.begin() + std::min<size_t>(r->light_count, r->light_list.size()),
                       [](const dai_light &l) { return l.type == DAI_LIGHT_AREA && l.intensity > 0.0f; });
}

void vk_area_lamps_destroy(dai_renderer *r) {
    dai_area_lamps *a = r->area_lamps;
    if (!a) return;
    vk_image_destroy(r, &a->table);
    if (a->sampler) vkDestroySampler(r->dev, a->sampler, nullptr);
    delete a;
    r->area_lamps = nullptr;
}
