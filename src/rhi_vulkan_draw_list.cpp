// Frustum culling, level of detail and draw call ordering.

#include "rhi_vulkan_frame.hpp"

#include <algorithm>

namespace {

struct Frustum {
    float planes[6][4];

    // Six planes straight out of the view projection (Gribb/Hartmann).
    explicit Frustum(const Mat4 &vp) {
        for (int p = 0; p < 6; ++p) {
            float sign = (p & 1) ? -1.0f : 1.0f;
            for (int c = 0; c < 4; ++c) planes[p][c] = vp.m[c * 4 + 3] + sign * vp.m[c * 4 + p / 2];
            float len = sqrtf(planes[p][0] * planes[p][0] + planes[p][1] * planes[p][1] +
                              planes[p][2] * planes[p][2]);
            if (len > 1e-8f) for (int c = 0; c < 4; ++c) planes[p][c] /= len;
        }
    }

    bool holds_sphere(const dai_vec3 &at, float radius) const {
        for (const auto &p : planes)
            if (p[0] * at.x + p[1] * at.y + p[2] * at.z + p[3] < -radius) return false;
        return true;
    }
};

bool ensure_instances(dai_renderer *r, uint32_t count) {
    if (count <= r->inst_capacity) return true;
    uint32_t cap = r->inst_capacity ? r->inst_capacity : 256;
    while (cap < count) cap *= 2;
    GpuBuffer nb{};
    if (!vk_make_buffer(r, (VkDeviceSize)cap * sizeof(dai_render_instance),
                        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                        &nb, true)) return false;
    vkDeviceWaitIdle(r->dev);
    vk_free_buffer(r, &r->inst);
    r->inst = nb;
    r->inst_capacity = cap;
    return true;
}

std::vector<uint32_t> visible_instances(dai_renderer *r, const dai_render_instance *inst, uint32_t count) {
    const Frustum frustum(vk_camera_viewproj(r, (float)r->width / (float)r->height));
    std::vector<uint32_t> visible;
    visible.reserve(count);
    for (uint32_t i = 0; i < count; ++i)
        if (!r->culling || frustum.holds_sphere(inst[i].position, vk_instance_radius(r, inst[i])))
            visible.push_back(i);
    r->last_visible = (uint32_t)visible.size();
    r->last_culled = count - r->last_visible;
    return visible;
}

// Writes the instances named by `order` behind `*written`, sorted by
// (material, mesh) so every pair is exactly one draw call.
void append_sorted(dai_renderer *r, const dai_render_instance *inst, const std::vector<uint32_t> &drawn,
                   std::vector<uint32_t> &order, std::vector<DrawRange> *ranges, uint32_t *written) {
    auto material_of = [&](uint32_t i) { return inst[i].material < r->materials.size() ? inst[i].material : 0u; };
    auto key = [&](uint32_t i) { return ((uint64_t)material_of(i) << 20) | drawn[i]; };
    std::stable_sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return key(a) < key(b); });

    dai_render_instance *dst = (dai_render_instance *)r->inst.mapped;
    for (uint32_t i : order) {
        dai_render_instance v = inst[i];
        v.mesh = drawn[i];
        v.material = material_of(i);
        if (v.roughness <= 0.0f) v.roughness = 1.0f;
        if (!ranges->empty() && ranges->back().mesh == v.mesh && ranges->back().material == v.material)
            ranges->back().count++;
        else ranges->push_back({ v.mesh, v.material, *written, 1 });
        dst[(*written)++] = v;
    }
}

} // namespace

bool vk_build_draw_list(dai_renderer *r, const dai_render_instance *inst, uint32_t count, DrawList *out) {
    // The stream holds the shadow section (ALL casters) plus the colour
    // section (visible only) - worst case twice the input count.
    if (!ensure_instances(r, count ? count * 2 : 1)) return false;

    std::vector<uint32_t> drawn(count);
    for (uint32_t i = 0; i < count; ++i) drawn[i] = vk_select_lod(r, inst[i]);

    // A caster outside the camera frustum still throws a shadow INTO it, so
    // the shadow section is built from all instances; culling it made shadows
    // pop at the frame edge.
    std::vector<uint32_t> casters;
    casters.reserve(count);
    for (uint32_t i = 0; i < count; ++i)
        if (!(inst[i].flags & DAI_RI_NO_SHADOW)) casters.push_back(i);
    std::vector<uint32_t> visible = visible_instances(r, inst, count);

    uint32_t written = 0;
    append_sorted(r, inst, drawn, casters, &out->shadow, &written);
    out->casters = written;
    append_sorted(r, inst, drawn, visible, &out->color, &written);
    return true;
}
