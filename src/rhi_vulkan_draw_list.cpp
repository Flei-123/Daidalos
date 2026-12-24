// Frustum culling, level of detail and draw call ordering.

#include "rhi_vulkan_frame.hpp"

#include <algorithm>

namespace {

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
        // a second view looks elsewhere, so it needs the whole list
        if (!r->culling || r->view2_active || frustum.holds_sphere(inst[i].position, vk_instance_radius(r, inst[i])))
            visible.push_back(i);
    r->last_visible = (uint32_t)visible.size();
    r->last_culled = count - r->last_visible;
    return visible;
}

uint32_t material_of(const dai_renderer *r, const dai_render_instance &in) {
    return in.material < r->materials.size() ? in.material : 0u;
}

bool is_glass(const dai_renderer *r, const dai_render_instance &in) {
    return r->materials[material_of(r, in)].p.scalars[3] > 0.0f;
}

// Moves what light gets through out of `order`, the farthest from the camera
// first.
std::vector<uint32_t> take_glass(const dai_renderer *r, const dai_render_instance *inst, std::vector<uint32_t> *order) {
    const auto solid_end = std::stable_partition(order->begin(), order->end(),
                                                 [&](uint32_t i) { return !is_glass(r, inst[i]); });
    std::vector<uint32_t> glass(solid_end, order->end());
    order->erase(solid_end, order->end());
    auto distance = [&](uint32_t i) {
        const dai_vec3 &p = inst[i].position;
        const float x = p.x - r->eye[0], y = p.y - r->eye[1], z = p.z - r->eye[2];
        return x * x + y * y + z * z;
    };
    std::stable_sort(glass.begin(), glass.end(), [&](uint32_t a, uint32_t b) { return distance(a) > distance(b); });
    return glass;
}

// Writes the instances named by `order` behind `*written`; neighbours that are
// the same mesh in the same material become one draw call.
void append(dai_renderer *r, const dai_render_instance *inst, const std::vector<uint32_t> &drawn,
            const std::vector<uint32_t> &order, std::vector<DrawRange> *ranges, uint32_t *written,
            uint64_t *hash = nullptr) {
    dai_render_instance *dst = (dai_render_instance *)r->inst.mapped;
    for (uint32_t i : order) {
        dai_render_instance v = inst[i];
        v.mesh = drawn[i];
        v.material = material_of(r, inst[i]);
        if (v.roughness <= 0.0f) v.roughness = 1.0f;
        if (!ranges->empty() && ranges->back().mesh == v.mesh && ranges->back().material == v.material)
            ranges->back().count++;
        else ranges->push_back({ v.mesh, v.material, *written, 1 });
        // hashed from the CPU copy: the instance buffer is uncached on many GPUs
        // and reading it back costs more than the frame
        if (hash) *hash = vk_hash(&v, sizeof(v), *hash);
        if (hash && v.joint_count) *hash ^= r->joint_hash;
        dst[(*written)++] = v;
    }
}

// Sorted by (material, mesh), so every pair is exactly one draw call.
void append_sorted(dai_renderer *r, const dai_render_instance *inst, const std::vector<uint32_t> &drawn,
                   std::vector<uint32_t> &order, std::vector<DrawRange> *ranges, uint32_t *written,
                   uint64_t *hash = nullptr) {
    auto key = [&](uint32_t i) { return ((uint64_t)material_of(r, inst[i]) << 20) | drawn[i]; };
    std::stable_sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return key(a) < key(b); });
    append(r, inst, drawn, order, ranges, written, hash);
}

// Each shadow view draws only what can reach it: the near cascade covers a few
// metres and would otherwise transform the whole forest.
void append_casters(dai_renderer *r, const dai_render_instance *inst, const std::vector<uint32_t> &drawn,
                    const std::vector<uint32_t> &casters, const ShadowSetup &shadow, DrawList *out,
                    uint32_t *written) {
    std::vector<uint32_t> inside;
    inside.reserve(casters.size());
    for (uint32_t v = 0; v < DAI_SHADOW_VIEWS; ++v) {
        if (v == DAI_RAIN_VIEW ? !shadow.rain : v >= DAI_SHADOW_CASCADES + shadow.spots) continue;
        const bool sun = v < DAI_SHADOW_CASCADES;
        if (sun && v >= r->cascades) continue;
        const Frustum view(shadow.viewproj[v]);
        inside.clear();
        for (uint32_t i : casters) {
            const float radius = vk_instance_radius(r, inst[i]);
            // the sun also shines past what stands between it and the box
            if (sun ? view.holds_caster(inst[i].position, radius) : view.holds_sphere(inst[i].position, radius))
                inside.push_back(i);
        }
        out->caster_hash[v] = kHashSeed;
        append_sorted(r, inst, drawn, inside, &out->shadow[v], written, &out->caster_hash[v]);
    }
}

} // namespace

bool vk_build_draw_list(dai_renderer *r, const dai_render_instance *inst, uint32_t count,
                        const ShadowSetup &shadow, const Mat4 *mirror, DrawList *out) {
    // The stream holds one section per shadow view, the colour section and
    // the mirrored one - worst case every instance in each of them.
    const uint32_t sections = r->cascades + shadow.spots + (shadow.rain ? 1 : 0) + (mirror ? 2 : 1);
    if (!ensure_instances(r, count ? count * sections : 1)) return false;

    std::vector<uint32_t> drawn(count);
    for (uint32_t i = 0; i < count; ++i) drawn[i] = vk_select_lod(r, inst[i]);

    // A caster outside the camera frustum still throws a shadow INTO it, so
    // casters are tested against the shadow views, never against the camera:
    // culling them by the view made shadows pop at the frame edge.
    std::vector<uint32_t> casters;
    casters.reserve(count);
    for (uint32_t i = 0; i < count; ++i)
        if (!(inst[i].flags & DAI_RI_NO_SHADOW) && !is_glass(r, inst[i])) casters.push_back(i);
    out->casters = (uint32_t)casters.size();
    std::vector<uint32_t> visible = visible_instances(r, inst, count);

    uint32_t written = 0;
    if (r->shadows) append_casters(r, inst, drawn, casters, shadow, out, &written);
    const std::vector<uint32_t> glass = take_glass(r, inst, &visible);
    append_sorted(r, inst, drawn, visible, &out->color, &written);
    append(r, inst, drawn, glass, &out->glass, &written);
    if (!mirror) return true;
    const Frustum frustum(*mirror);
    std::vector<uint32_t> mirrored;
    for (uint32_t i = 0; i < count; ++i)
        if (frustum.holds_sphere(inst[i].position, vk_instance_radius(r, inst[i])) && !is_glass(r, inst[i]))
            mirrored.push_back(i);
    append_sorted(r, inst, drawn, mirrored, &out->mirror, &written);
    return true;
}
