// Frustum culling, level of detail and draw call ordering.

#include "rhi_vulkan_lod.hpp"
#include "rhi_vulkan_scatter.hpp"

#include <algorithm>

namespace {

std::vector<uint32_t> visible_instances(dai_renderer *r, const dai_render_instance *inst, uint32_t count) {
    const Frustum frustum(vk_camera_viewproj(r, vk_view_aspect(r)));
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

// One level of detail of one instance.
struct Drawn {
    uint32_t instance, mesh, pattern;       // see PatternShare::flags()
};

std::vector<Drawn> levels_of(const std::vector<uint32_t> &order, const std::vector<LodMeshes> &lods) {
    std::vector<Drawn> out;
    out.reserve(order.size());
    for (uint32_t i : order)
        for (uint32_t k = 0; k < lods[i].count; ++k) out.push_back({ i, lods[i].mesh[k], lods[i].share[k].flags() });
    return out;
}

// Writes `order` behind `*written`; neighbours that are the same mesh in the same
// material become one draw call.
void append(dai_renderer *r, const dai_render_instance *inst, const std::vector<Drawn> &order,
            std::vector<DrawRange> *ranges, uint32_t *written, uint64_t *hash = nullptr) {
    dai_render_instance *dst = (dai_render_instance *)r->frame->instances.mapped;
    for (const Drawn &d : order) {
        dai_render_instance v = inst[d.instance];
        v.mesh = d.mesh;
        v.material = material_of(r, inst[d.instance]);
        v.flags = (v.flags & HOST_FLAGS) | d.pattern;
        const bool fading = d.pattern != 0;
        if (v.roughness <= 0.0f) v.roughness = 1.0f;
        if (!ranges->empty() && ranges->back().mesh == v.mesh && ranges->back().material == v.material &&
            ranges->back().fading == fading) ranges->back().count++;
        else ranges->push_back({ v.mesh, v.material, *written, 1, fading });
        // hashed from the CPU copy: the instance buffer is uncached on many GPUs
        // and reading it back costs more than the frame
        if (hash) *hash = vk_hash(&v, sizeof(v), *hash);
        if (hash && v.joint_count) *hash ^= r->joint_hash;
        dst[(*written)++] = v;
    }
}

// Sorted by (material, mesh, fading), so each of these is exactly one draw call.
void append_sorted(dai_renderer *r, const dai_render_instance *inst, std::vector<Drawn> order,
                   std::vector<DrawRange> *ranges, uint32_t *written, uint64_t *hash = nullptr) {
    auto key = [&](const Drawn &d) {
        return ((uint64_t)material_of(r, inst[d.instance]) << 32) | (uint64_t)d.mesh << 1 | (d.pattern != 0);
    };
    std::stable_sort(order.begin(), order.end(), [&](const Drawn &a, const Drawn &b) { return key(a) < key(b); });
    append(r, inst, order, ranges, written, hash);
}

bool draws_shadow_view(const dai_renderer *r, const ShadowSetup &shadow, uint32_t view) {
    if (view < DAI_SHADOW_CASCADES) return view < r->cascades;
    return view == DAI_RAIN_VIEW ? shadow.rain : view < DAI_SHADOW_CASCADES + shadow.lamps;
}

// The scattered copies of every section, picked before any is written: the
// buffer has to hold all of them.
struct Scattered {
    ScatterPick shadow[DAI_SHADOW_VIEWS], color, mirror;
    uint32_t instances = 0;
};

Scattered pick_scattered(dai_renderer *r, const ShadowSetup &shadow, const Mat4 *mirror) {
    Scattered s;
    if (!r->scatters) return s;
    for (uint32_t v = 0; r->shadows && v < DAI_SHADOW_VIEWS; ++v) {
        if (!draws_shadow_view(r, shadow, v)) continue;
        const Frustum view(shadow.viewproj[v]);
        s.shadow[v] = vk_scatter_pick(r, v < DAI_SHADOW_CASCADES ? ScatterView::Sun : ScatterView::Lamp, &view);
        s.instances += s.shadow[v].instances;
    }
    const Frustum camera(vk_camera_viewproj(r, vk_view_aspect(r)));
    s.color = vk_scatter_pick_seen(r, r->culling && !r->view2_active ? &camera : nullptr);
    if (mirror) {
        const Frustum mirrored(*mirror);
        s.mirror = vk_scatter_pick(r, ScatterView::Mirror, &mirrored);
    }
    s.instances += s.color.instances + s.mirror.instances;
    return s;
}

// What every shadow view draws, picked before any is written like the scattered copies.
struct Casters {
    std::vector<Drawn> view[DAI_SHADOW_VIEWS];
    size_t instances = 0;
};

// Each view draws only what can reach it: the near cascade covers a few metres and
// would otherwise transform the whole forest.
std::vector<uint32_t> casters_inside(const dai_renderer *r, const dai_render_instance *inst,
                                     const std::vector<uint32_t> &casters, const Frustum &view, bool sun) {
    std::vector<uint32_t> inside;
    for (uint32_t i : casters) {
        const float radius = vk_instance_radius(r, inst[i]);
        // the sun also shines past what stands between it and the box
        if (sun ? view.holds_caster(inst[i].position, radius) : view.holds_sphere(inst[i].position, radius))
            inside.push_back(i);
    }
    return inside;
}

Casters pick_casters(const dai_renderer *r, const dai_render_instance *inst, const std::vector<LodMeshes> &seen,
                     const std::vector<uint32_t> &casters, const ShadowSetup &shadow) {
    Casters c;
    std::vector<LodMeshes> lods = seen;
    for (uint32_t v = 0; r->shadows && v < DAI_SHADOW_VIEWS; ++v) {
        if (!draws_shadow_view(r, shadow, v)) continue;
        const std::vector<uint32_t> inside = casters_inside(r, inst, casters, Frustum(shadow.viewproj[v]), v < DAI_SHADOW_CASCADES);
        const bool lamp = v >= DAI_SHADOW_CASCADES && v != DAI_RAIN_VIEW;
        if (lamp) {
            const LodRule rule(r, shadow.lamp_eye[v - DAI_SHADOW_CASCADES]);
            for (uint32_t i : inside) lods[i] = vk_select_lods(r, rule, inst[i]);
        }
        c.view[v] = levels_of(inside, lamp ? lods : seen);
        c.instances += c.view[v].size();
    }
    return c;
}

void append_casters(dai_renderer *r, const dai_render_instance *inst, const Casters &casters, const ShadowSetup &shadow,
                    const Scattered &scattered, DrawList *out, uint32_t *written) {
    for (uint32_t v = 0; v < DAI_SHADOW_VIEWS; ++v) {
        if (!draws_shadow_view(r, shadow, v)) continue;
        out->caster_hash[v] = kHashSeed;
        append_sorted(r, inst, casters.view[v], &out->shadow[v], written, &out->caster_hash[v]);
        vk_scatter_append(r, scattered.shadow[v], &out->shadow[v], written, &out->caster_hash[v]);
    }
}

} // namespace

bool vk_build_draw_list(dai_renderer *r, const dai_render_instance *inst, uint32_t count,
                        const ShadowSetup &shadow, const Mat4 *mirror, DrawList *out) {
    const Scattered scattered = pick_scattered(r, shadow, mirror);
    std::vector<LodMeshes> lods(count);
    const LodRule rule(r);
    size_t levels = 0;
    for (uint32_t i = 0; i < count; ++i) levels += (lods[i] = vk_select_lods(r, rule, inst[i])).count;

    // A caster outside the camera frustum still throws a shadow INTO it, so
    // casters are tested against the shadow views, never against the camera:
    // culling them by the view made shadows pop at the frame edge.
    std::vector<uint32_t> throwing;
    throwing.reserve(count);
    for (uint32_t i = 0; i < count; ++i)
        if (!(inst[i].flags & DAI_RI_NO_SHADOW) && !is_glass(r, inst[i])) throwing.push_back(i);
    out->casters = (uint32_t)throwing.size() + scattered.instances;
    const Casters casters = pick_casters(r, inst, lods, throwing, shadow);

    // the camera and the mirror show every instance at worst
    const size_t bytes = (casters.instances + levels * (mirror ? 2 : 1) + scattered.instances) * sizeof(dai_render_instance);
    if (!vk_frame_reserve(r, &r->frame->instances, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, bytes)) return false;
    std::vector<uint32_t> visible = visible_instances(r, inst, count);

    uint32_t written = 0;
    if (r->shadows) append_casters(r, inst, casters, shadow, scattered, out, &written);
    const std::vector<uint32_t> glass = take_glass(r, inst, &visible);
    append_sorted(r, inst, levels_of(visible, lods), &out->color, &written);
    vk_scatter_append(r, scattered.color, &out->color, &written);
    append(r, inst, levels_of(glass, lods), &out->glass, &written);
    if (!mirror) return true;
    const Frustum frustum(*mirror);
    std::vector<uint32_t> mirrored;
    for (uint32_t i = 0; i < count; ++i)
        if (frustum.holds_sphere(inst[i].position, vk_instance_radius(r, inst[i])))
            mirrored.push_back(i);
    const std::vector<uint32_t> mirrored_glass = take_glass(r, inst, &mirrored);
    append_sorted(r, inst, levels_of(mirrored, lods), &out->mirror, &written);
    vk_scatter_append(r, scattered.mirror, &out->mirror, &written);
    append(r, inst, levels_of(mirrored_glass, lods), &out->mirror_glass, &written);
    return true;
}
