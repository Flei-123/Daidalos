// Frustum culling, level of detail and draw call ordering.

#include "rhi_vulkan_glass.hpp"
#include "rhi_vulkan_lod.hpp"
#include "rhi_vulkan_motion.hpp"
#include "rhi_vulkan_scatter.hpp"
#include "rhi_vulkan_water.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace {

const float BESIDE_A_SURFACE = 10.0f;   // texels: its normal offset and the filter of shadow_maps.glsl

std::vector<uint32_t> visible_instances(dai_renderer *r, const dai_render_instance *inst, uint32_t count) {
    const Frustum frustum(vk_camera_viewproj(r, vk_view_aspect(r)));
    std::vector<uint32_t> visible;
    visible.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        if ((inst[i].flags & DAI_RI_UNSEEN) && !r->side_view) continue;
        // a second view looks elsewhere, so it needs the whole list
        if (!r->culling || r->view2_active || frustum.holds_sphere(inst[i].position, vk_instance_radius(r, inst[i])))
            visible.push_back(i);
    }
    r->last_culled = count - (uint32_t)visible.size();
    vk_hide_occluded(r, inst, &visible);
    r->last_visible = (uint32_t)visible.size();
    return visible;
}

uint32_t material_of(const dai_renderer *r, const dai_render_instance &in) {
    return in.material < r->materials.size() ? in.material : 0u;
}

bool is_glass(const dai_renderer *r, const dai_render_instance &in) { return vk_is_glass(r, material_of(r, in)); }

// Moves what light gets through out of `order`, the farthest from the camera first.
std::vector<uint32_t> take_glass(const dai_renderer *r, const dai_render_instance *inst, std::vector<uint32_t> *order) {
    const auto solid_end = std::stable_partition(order->begin(), order->end(),
                                                 [&](uint32_t i) { return !is_glass(r, inst[i]); });
    std::vector<uint32_t> glass(solid_end, order->end());
    order->erase(solid_end, order->end());
    std::stable_sort(glass.begin(), glass.end(), [&](uint32_t a, uint32_t b) {
        return vk_glass_distance(r, inst[a]) > vk_glass_distance(r, inst[b]);
    });
    return glass;
}

// One level of detail of one instance.
struct Drawn {
    uint32_t instance, mesh, pattern;       // see PatternShare::flags()
};

std::vector<Drawn> levels_of(const dai_renderer *r, const std::vector<uint32_t> &order, const std::vector<LodMeshes> &lods) {
    std::vector<Drawn> out;
    out.reserve(order.size());
    for (uint32_t i : order)
        for (uint32_t k = 0; k < lods[i].count; ++k)
            if (!r->meshes[lods[i].mesh[k]].nothing_to_draw()) out.push_back({ i, lods[i].mesh[k], lods[i].share[k].flags() });
    return out;
}

// Neighbours that are the same mesh in the same material are one draw call.
void join(std::vector<DrawRange> *ranges, const DrawRange &g) {
    DrawRange *last = ranges->empty() ? nullptr : &ranges->back();
    if (last && last->mesh == g.mesh && last->material == g.material && last->fading == g.fading &&
        last->bends == g.bends && last->worn == g.worn && !g.new_picture) {
        last->count += g.count;
        last->area = vk_glass_both(last->area, g.area);
        last->blurs |= g.blurs;
    } else ranges->push_back(g);
}

// Writes `order` behind `*written`.
void append(dai_renderer *r, const dai_render_instance *inst, const std::vector<Drawn> &order,
            std::vector<DrawRange> *ranges, uint32_t *written, CasterTrace *trace = nullptr) {
    dai_render_instance *dst = (dai_render_instance *)r->frame->instances.mapped;
    for (const Drawn &d : order) {
        dai_render_instance v = inst[d.instance];
        v.mesh = d.mesh;
        v.material = material_of(r, inst[d.instance]);
        v.flags = (v.flags & HOST_FLAGS) | d.pattern;
        if (v.roughness <= 0.0f) v.roughness = 1.0f;
        join(ranges, { v.mesh, v.material, *written, 1, d.pattern != 0 });
        if (trace) vk_trace_caster(trace, v, r->meshes[v.mesh].version, vk_instance_radius(r, inst[d.instance]), r->joints.data(), r->joints.size(),
                                   vk_face_mark(r, inst[d.instance].face, r->meshes[v.mesh].shapes));
        dst[(*written)++] = v;
    }
}

// By (material, mesh, fading), so each of these is exactly one draw call.
void sort_for_drawing(const dai_renderer *r, const dai_render_instance *inst, std::vector<Drawn> *order) {
    auto key = [&](const Drawn &d) {
        return ((uint64_t)material_of(r, inst[d.instance]) << 32) | (uint64_t)d.mesh << 1 | (d.pattern != 0);
    };
    std::stable_sort(order->begin(), order->end(), [&](const Drawn &a, const Drawn &b) { return key(a) < key(b); });
}

void append_sorted(dai_renderer *r, const dai_render_instance *inst, std::vector<Drawn> order,
                   std::vector<DrawRange> *ranges, uint32_t *written, CasterTrace *trace = nullptr) {
    sort_for_drawing(r, inst, &order);
    append(r, inst, order, ranges, written, trace);
}

bool knows_motion(const dai_renderer *r, uint32_t count) { return vk_motion_on(r) && count && r->motion.earlier.size() == count; }

// What has moved, where it is and then, in the same order, where it was.
void append_moving(dai_renderer *r, const dai_render_instance *inst, const std::vector<Drawn> &seen, MovingThings *out,
                   uint32_t *written) {
    std::vector<Drawn> moving;
    std::copy_if(seen.begin(), seen.end(), std::back_inserter(moving),
                 [&](const Drawn &d) { return vk_motion_has_moved(r, inst[d.instance], d.instance); });
    sort_for_drawing(r, inst, &moving);
    out->count = (uint32_t)moving.size();
    std::vector<DrawRange> same;
    append(r, inst, moving, &out->ranges, written);
    append(r, r->motion.earlier.data(), moving, &same, written);
}

// What the camera sees through: each pane says whether it bends light.
void append_glass(dai_renderer *r, const dai_render_instance *inst, const std::vector<uint32_t> &order,
                  const std::vector<LodMeshes> &lods, std::vector<DrawRange> *ranges, uint32_t *written) {
    const Mat4 viewproj = vk_camera_viewproj(r, vk_view_aspect(r));
    const std::vector<bool> fresh = vk_glass_new_pictures(r, inst, order, viewproj);
    for (size_t i = 0; i < order.size(); ++i) {
        std::vector<DrawRange> pane;
        append(r, inst, levels_of(r, { order[i] }, lods), &pane, written);
        for (DrawRange &g : pane) {
            g.bends = vk_glass_bends(r, inst[order[i]]);
            g.worn = vk_glass_worn(r, inst[order[i]]);
            g.blurs = vk_glass_blurs(r, inst[order[i]]);
            g.area = vk_glass_area(r, inst[order[i]], viewproj);
        }
        if (!pane.empty()) pane.front().new_picture = fresh[i];
        for (const DrawRange &g : pane) join(ranges, g);
    }
}

bool draws_shadow_view(const dai_renderer *r, const ShadowSetup &shadow, uint32_t view) {
    if (view < DAI_SHADOW_CASCADES) return view < r->cascades;
    return view == DAI_RAIN_VIEW ? shadow.rain : view < DAI_SHADOW_CASCADES + shadow.lamps;
}

// How fine a shadow view shows things.
LodRule rule_of(const dai_renderer *r, const ShadowSetup &shadow, uint32_t view) {
    if (view < DAI_SHADOW_CASCADES) return LodRule(r, shadow.sun_half[view], r->sun->size);
    if (view == DAI_RAIN_VIEW) return LodRule(r);
    return LodRule(r, shadow.lamp_eye[view - DAI_SHADOW_CASCADES]);
}

// `mirror`: the camera of the water, null = there is none.
ViewVolume volume_of(const dai_renderer *r, const ShadowSetup &shadow, uint32_t view, const Reflection *mirror) {
    ViewVolume v;
    v.box.push_back(Frustum(shadow.viewproj[view]));
    v.sun = view < DAI_SHADOW_CASCADES;
    if (!v.sun || !r->culling || r->view2_active) return v;
    std::copy(r->sun_dir, r->sun_dir + 3, v.sun_dir);
    // solid_shadow() reads a cascade up to its split, some texels to the side of a surface
    const float texel = 2.0f * shadow.sun_half[view] / (float)r->sun->size;
    v.reach = view + 1 < r->cascades ? shadow.splits[view + 1] + BESIDE_A_SURFACE * texel : INFINITY;
    v.eyes.push_back({ Frustum(vk_camera_viewproj(r, vk_view_aspect(r))), { r->eye[0], r->eye[1], r->eye[2] } });
    if (mirror) v.eyes.push_back({ Frustum(mirror->viewproj), { mirror->eye[0], mirror->eye[1], mirror->eye[2] } });
    return v;
}

// The scattered copies of every section, picked before any is written: the
// buffer has to hold all of them.
struct Scattered {
    ScatterPick shadow[DAI_SHADOW_VIEWS], color, mirror;
    uint32_t instances = 0;
};

Scattered pick_scattered(dai_renderer *r, const ShadowSetup &shadow, const Reflection *mirror) {
    Scattered s;
    if (!r->scatters) return s;
    for (uint32_t v = 0; r->shadows && v < DAI_SHADOW_VIEWS; ++v) {
        if (!draws_shadow_view(r, shadow, v)) continue;
        const ViewVolume volume = volume_of(r, shadow, v, mirror);
        s.shadow[v] = vk_scatter_pick(r, volume.sun ? ScatterView::Sun : ScatterView::Lamp, volume, volume.sun ? rule_of(r, shadow, v) : LodRule(r));
        s.instances += s.shadow[v].instances;
    }
    ViewVolume camera, mirrored;
    if (r->culling && !r->view2_active) camera.box.push_back(Frustum(vk_camera_viewproj(r, vk_view_aspect(r))));
    s.color = vk_scatter_pick_seen(r, camera);
    if (mirror) {
        mirrored.box.push_back(Frustum(mirror->viewproj));
        s.mirror = vk_scatter_pick(r, ScatterView::Mirror, mirrored, LodRule(r, *mirror));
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
                                     const std::vector<uint32_t> &casters, const ViewVolume &volume, const LodRule &rule) {
    std::vector<uint32_t> inside;
    for (uint32_t i : casters) {
        const float radius = vk_instance_radius(r, inst[i]);
        if (rule.leaves_a_mark(radius) && volume.holds(inst[i].position, radius)) inside.push_back(i);
    }
    return inside;
}

Casters pick_casters(const dai_renderer *r, const dai_render_instance *inst, uint32_t count,
                     const std::vector<uint32_t> &casters, const ShadowSetup &shadow, const Reflection *mirror) {
    Casters c;
    std::vector<LodMeshes> lods(count);
    for (uint32_t v = 0; r->shadows && v < DAI_SHADOW_VIEWS; ++v) {
        if (!draws_shadow_view(r, shadow, v)) continue;
        const LodRule rule = rule_of(r, shadow, v);
        const std::vector<uint32_t> inside = casters_inside(r, inst, casters, volume_of(r, shadow, v, mirror), rule);
        for (uint32_t i : inside) lods[i] = vk_select_lods(r, rule, inst[i]);
        c.view[v] = levels_of(r, inside, lods);
        c.instances += c.view[v].size();
    }
    return c;
}

void append_casters(dai_renderer *r, const dai_render_instance *inst, const Casters &casters, const ShadowSetup &shadow,
                    const Scattered &scattered, DrawList *out, uint32_t *written) {
    for (uint32_t v = 0; v < DAI_SHADOW_VIEWS; ++v) {
        if (!draws_shadow_view(r, shadow, v)) continue;
        out->casts[v].exact = kHashSeed;
        append_sorted(r, inst, casters.view[v], &out->shadow[v], written, &out->casts[v]);
        vk_scatter_append(r, scattered.shadow[v], &out->shadow[v], written, &out->casts[v].exact);
    }
}

} // namespace

// Does the shadow of what is at `at` come that near to the eye?
static bool passes_near(const dai_vec3 &eye, const dai_vec3 &at, const float sun[3], float distance) {
    if (std::isinf(distance)) return true;
    const float d[3] = { at.x - eye.x, at.y - eye.y, at.z - eye.z };
    const float along = std::max(0.0f, d[0] * sun[0] + d[1] * sun[1] + d[2] * sun[2]);
    float squared = 0;
    for (int i = 0; i < 3; ++i) squared += (d[i] - sun[i] * along) * (d[i] - sun[i] * along);
    return squared <= distance * distance;
}

bool ViewVolume::holds(const dai_vec3 &at, float radius) const {
    for (const Frustum &b : box)
        if (!(sun ? b.holds_caster(at, radius) : b.holds_sphere(at, radius))) return false;
    if (eyes.empty()) return true;
    return std::any_of(eyes.begin(), eyes.end(), [&](const Eye &eye) {
        return eye.sees.shaded_by(at, radius, sun_dir) && passes_near(eye.at, at, sun_dir, reach + radius);
    });
}

bool vk_build_draw_list(dai_renderer *r, const dai_render_instance *inst, uint32_t count,
                        const ShadowSetup &shadow, const Reflection *mirror, DrawList *out) {
    const Scattered scattered = pick_scattered(r, shadow, mirror);
    std::vector<LodMeshes> lods(count);
    const LodRule rule(r);
    size_t levels = 0;
    for (uint32_t i = 0; i < count; ++i) levels += (lods[i] = vk_select_lods(r, rule, inst[i])).count;

    // A caster outside the camera frustum still throws a shadow INTO it, so these
    // are tested against the shadow views and along the light, never against the
    // camera alone: that made shadows pop at the frame edge.
    std::vector<uint32_t> throwing;
    throwing.reserve(count);
    for (uint32_t i = 0; i < count; ++i)
        if (!(inst[i].flags & DAI_RI_NO_SHADOW) && !is_glass(r, inst[i])) throwing.push_back(i);
    out->casters = (uint32_t)throwing.size() + scattered.instances;
    const Casters casters = pick_casters(r, inst, count, throwing, shadow, mirror);

    std::vector<LodMeshes> mirrored_lods(mirror ? count : 0);
    if (mirror) {
        const LodRule by_mirror(r, *mirror);
        for (uint32_t i = 0; i < count; ++i) levels += (mirrored_lods[i] = vk_select_lods(r, by_mirror, inst[i])).count;
    }
    // the camera and the mirror show every instance at worst
    const bool motion = knows_motion(r, count);
    const size_t bytes = (casters.instances + levels * (motion ? 3 : 1) + scattered.instances) * sizeof(dai_render_instance);
    if (!vk_frame_reserve(r, &r->frame->instances, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, bytes)) return false;
    std::vector<uint32_t> visible = visible_instances(r, inst, count);

    uint32_t written = 0;
    if (r->shadows) append_casters(r, inst, casters, shadow, scattered, out, &written);
    const std::vector<uint32_t> glass = take_glass(r, inst, &visible);
    const std::vector<Drawn> seen = levels_of(r, visible, lods);
    append_sorted(r, inst, seen, &out->color, &written);
    if (motion) append_moving(r, inst, seen, &out->moving, &written);
    vk_scatter_append(r, scattered.color, &out->color, &written);
    append_glass(r, inst, glass, lods, &out->glass, &written);
    if (!mirror) return true;
    const Frustum frustum(mirror->viewproj);
    std::vector<uint32_t> mirrored;
    for (uint32_t i = 0; i < count; ++i)
        if (frustum.holds_sphere(inst[i].position, vk_instance_radius(r, inst[i])))
            mirrored.push_back(i);
    const std::vector<uint32_t> mirrored_glass = take_glass(r, inst, &mirrored);
    append_sorted(r, inst, levels_of(r, mirrored, mirrored_lods), &out->mirror, &written);
    vk_scatter_append(r, scattered.mirror, &out->mirror, &written);
    append(r, inst, levels_of(r, mirrored_glass, mirrored_lods), &out->mirror_glass, &written);
    return true;
}
