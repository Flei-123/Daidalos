// Which instances are not worth drawing: those wholly behind walls or hills.
// Only the camera's list; shadows and the mirror look from elsewhere.

#include "rhi_vulkan.hpp"
#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_glass.hpp"
#include "cull/quat.hpp"
#include "cull/solid_box.hpp"

#include <algorithm>
#include <cmath>

namespace {

const uint32_t PICTURE_LINES = 216;         // of the occlusion picture; enough for walls, cheap on any CPU
const size_t MOST_OCCLUDERS = 192;
const float LEAST_APPARENT = 0.004f;        // face area / distance^2: smaller ones cover next to nothing

// Opaque all over, standing as drawn: no glass, no holes, no skin.
bool may_hide(const dai_renderer *r, const dai_render_instance &in) {
    if (in.mesh >= r->meshes.size() || !r->meshes[in.mesh].solid_box || in.joint_count) return false;
    const uint32_t material = in.material < r->materials.size() ? in.material : 0u;
    if (vk_is_glass(r, material) || r->materials[material].p.base_color[3] > 0.0f) return false;
    return in.scale.x > 0 && in.scale.y > 0 && in.scale.z > 0;
}

daicull::Box solid_of(const dai_renderer *r, const dai_render_instance &in) {
    const MeshEntry &e = r->meshes[in.mesh];
    const dai_vec3 middle{ (e.box_lo.x + e.box_hi.x) * 0.5f * in.scale.x,
                           (e.box_lo.y + e.box_hi.y) * 0.5f * in.scale.y,
                           (e.box_lo.z + e.box_hi.z) * 0.5f * in.scale.z };
    const dai_vec3 half{ (e.box_hi.x - e.box_lo.x) * 0.5f * in.scale.x,
                         (e.box_hi.y - e.box_lo.y) * 0.5f * in.scale.y,
                         (e.box_hi.z - e.box_lo.z) * 0.5f * in.scale.z };
    return daicull::box_of(in.position, in.rotation, middle, half);
}

float apparent(const daicull::Box &b, dai_vec3 eye) {
    const dai_vec3 size{ b.hi.x - b.lo.x, b.hi.y - b.lo.y, b.hi.z - b.lo.z };
    const float face = std::max({ size.x * size.y, size.y * size.z, size.x * size.z });
    const dai_vec3 at = daicull::rotated(daicull::inverse(b.turn), eye);
    float apart = 0;
    for (int i = 0; i < 3; ++i) {
        const float d = std::max({ daicull::axis(b.lo, i) - daicull::axis(at, i),
                                   daicull::axis(at, i) - daicull::axis(b.hi, i), 0.0f });
        apart += d * d;
    }
    return face / std::max(apart, 1.0f);
}

std::vector<daicull::Box> occluders(const dai_renderer *r, const dai_render_instance *inst,
                                    const std::vector<uint32_t> &visible, dai_vec3 eye) {
    std::vector<daicull::Box> boxes;
    for (uint32_t i : visible)
        if (may_hide(r, inst[i])) boxes.push_back(solid_of(r, inst[i]));
    daicull::join_boxes(&boxes);
    std::vector<std::pair<float, size_t>> ranked;
    for (size_t i = 0; i < boxes.size(); ++i) {
        const float size = apparent(boxes[i], eye);
        if (size > LEAST_APPARENT) ranked.push_back({ size, i });
    }
    std::sort(ranked.begin(), ranked.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    ranked.resize(std::min(ranked.size(), MOST_OCCLUDERS));
    std::vector<daicull::Box> best;
    for (const auto &entry : ranked) best.push_back(boxes[entry.second]);
    return best;
}

// A screen or mirror has to be drawn: its sight query (rhi_vulkan_sight.cpp) is what says it is hidden.
bool asks_for_sight(dai_renderer *r, const dai_render_instance &in) {
    return in.material < r->materials.size() && vk_is_display(r, r->materials[in.material].tex[MAP_EMISSIVE]);
}

// Around everything the instance can draw, as for the frustum.
daicull::Box bounds_of(const dai_renderer *r, const dai_render_instance &in) {
    const MeshEntry &e = r->meshes[in.mesh < r->meshes.size() ? in.mesh : (uint32_t)DAI_MESH_BOX];
    const dai_vec3 half{ std::fabs(in.scale.x) * e.extent[0], std::fabs(in.scale.y) * e.extent[1] + std::fabs(in.param),
                         std::fabs(in.scale.z) * e.extent[2] };
    return daicull::box_of(in.position, in.rotation, {}, half);
}

}  // namespace

void vk_hide_occluded(dai_renderer *r, const dai_render_instance *inst, std::vector<uint32_t> *visible) {
    r->last_hidden = 0;
    // a second view looks elsewhere, and without perspective nothing is behind a near thing in this sense.
    // A side view may be a mirror, whose eye is behind the wall it hangs on. A
    // probe takes six small faces at once, where the culling costs more than it saves.
    if (!r->occlusion || !r->culling || r->view2_active || r->side_view || r->ortho_size > 0.0f ||
        vk_reflection_probes_capturing(r)) return;
    const float aspect = vk_view_aspect(r);
    const Viewpoint camera = vk_viewpoint(r, aspect);
    const Mat4 viewproj = mat_mul(camera.proj, camera.view);
    const dai_vec3 eye{ camera.eye[0], camera.eye[1], camera.eye[2] };
    const uint32_t width = std::max(16u, (uint32_t)std::lround((float)PICTURE_LINES * aspect));
    r->hiding.begin(viewproj.m, eye, r->znear, width, PICTURE_LINES);
    // what the picture already covers completely cannot add anything to it: not worth filling
    for (const daicull::Box &box : occluders(r, inst, *visible, eye))
        if (!r->hiding.hides(box)) r->hiding.add_box(box);
    vk_terrain_occluders(r, &r->hiding);
    const auto hidden = std::remove_if(visible->begin(), visible->end(), [&](uint32_t i) {
        return !inst[i].joint_count && !asks_for_sight(r, inst[i]) && r->hiding.hides(bounds_of(r, inst[i]));
    });
    r->last_hidden = (uint32_t)(visible->end() - hidden);
    visible->erase(hidden, visible->end());
}
