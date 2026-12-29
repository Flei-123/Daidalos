// Which glass bends light, and when one pane has to show another one behind it.
#include "rhi_vulkan_glass.hpp"

#include "dai_vecmath.hpp"

#include <algorithm>
#include <cmath>

namespace {

// Each costs a copy of the frame. What stands in front of even more glass covers it.
const int MOST_NEW_PICTURES = 3;
const float TOUCHING = 0.004f;      // of half the picture: neighbours share an edge, they do not cover each other

const float AREA_MARGIN = 3.0f;     // pixels: edge samples, and the camera that trembles for antialiasing

struct ScreenBox {
    float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f };

    void add(float x, float y) {
        lo[0] = std::min(lo[0], x); lo[1] = std::min(lo[1], y);
        hi[0] = std::max(hi[0], x); hi[1] = std::max(hi[1], y);
    }
    bool covers(const ScreenBox &o) const {
        for (int i = 0; i < 2; ++i)
            if (std::min(hi[i], o.hi[i]) - std::max(lo[i], o.lo[i]) <= TOUCHING) return false;
        return true;
    }
};

ScreenBox box_of(const dai_renderer *r, const dai_render_instance &in, const Mat4 &vp) {
    const float *e = r->meshes[in.mesh < r->meshes.size() ? in.mesh : 0].extent;
    ScreenBox box;
    for (int k = 0; k < 8; ++k) {
        const dai_vec3 corner{ (k & 1 ? e[0] : -e[0]) * in.scale.x, (k & 2 ? e[1] : -e[1]) * in.scale.y,
                               (k & 4 ? e[2] : -e[2]) * in.scale.z };
        const dai_vec3 p = daimath::rotate(in.rotation, corner);
        const float x = p.x + in.position.x, y = p.y + in.position.y, z = p.z + in.position.z;
        const float w = vp.m[3] * x + vp.m[7] * y + vp.m[11] * z + vp.m[15];
        if (w <= r->znear) {        // reaches behind the eye
            box.add(-1, -1);
            box.add(1, 1);
            return box;
        }
        box.add((vp.m[0] * x + vp.m[4] * y + vp.m[8] * z + vp.m[12]) / w, (vp.m[1] * x + vp.m[5] * y + vp.m[9] * z + vp.m[13]) / w);
    }
    return box;
}

} // namespace

bool vk_is_glass(const dai_renderer *r, uint32_t material) { return r->materials[material].p.scalars[3] > 0.0f; }

static const MaterialPush &look_of(const dai_renderer *r, const dai_render_instance &in) {
    return r->materials[in.material < r->materials.size() ? in.material : 0].p;
}

std::pair<float, float> vk_glass_distance(const dai_renderer *r, const dai_render_instance &in) {
    const float *e = r->meshes[in.mesh < r->meshes.size() ? in.mesh : 0].extent;
    const dai_vec3 eye = daimath::rotate(daimath::conjugate(in.rotation), { r->eye[0] - in.position.x, r->eye[1] - in.position.y, r->eye[2] - in.position.z });
    const auto outside = [](float at, float half) { return std::max(std::fabs(at) - std::fabs(half), 0.0f); };
    const float x = outside(eye.x, e[0] * in.scale.x), y = outside(eye.y, e[1] * in.scale.y), z = outside(eye.z, e[2] * in.scale.z);
    return { x * x + y * y + z * z, eye.x * eye.x + eye.y * eye.y + eye.z * eye.z };
}

bool vk_glass_worn(const dai_renderer *r, const dai_render_instance &in) {
    const MaterialPush &p = look_of(r, in);
    return p.scalars[3] > 0.0f && (in.cracks || in.drops || p.nature[2] > 0.0f || p.nature[3] > 0.0f);
}

bool vk_glass_blurs(const dai_renderer *r, const dai_render_instance &in) {
    const MaterialPush &p = look_of(r, in);
    const float roughness = p.scalars[1] * (in.roughness > 0.0f ? in.roughness : 1.0f);
    return p.scalars[3] > 0.0f && (roughness > CLEAR_ROUGHNESS || in.cracks || p.nature[2] > 0.0f);
}

bool vk_glass_bends(const dai_renderer *r, const dai_render_instance &in) {
    const MaterialPush &p = look_of(r, in);
    return p.scalars[3] > 0.0f && (p.nature[0] > 0.0f || vk_glass_blurs(r, in) || vk_glass_worn(r, in));
}

VkRect2D vk_glass_area(const dai_renderer *r, const dai_render_instance &in, const Mat4 &viewproj) {
    const VkRect2D whole{ { 0, 0 }, { r->width, r->height } };
    // bones and rounded shapes reach out of the box of their mesh; a second view has its own camera
    if (in.joint_count || in.param != 0.0f || vk_view_count(r) > 1) return whole;
    const ScreenBox box = box_of(r, in, viewproj);
    float view[4];
    vk_view_pixels(r, 0, view);
    const auto pixel = [&](float at, int axis, float margin) {
        const float x = view[axis] + (at * 0.5f + 0.5f) * view[axis + 2] + margin;
        return (int32_t)std::min(std::max(x, 0.0f), (float)(axis ? r->height : r->width));
    };
    const int32_t x0 = pixel(box.lo[0], 0, -AREA_MARGIN), y0 = pixel(box.lo[1], 1, -AREA_MARGIN);
    const int32_t x1 = pixel(box.hi[0], 0, AREA_MARGIN), y1 = pixel(box.hi[1], 1, AREA_MARGIN);
    return { { x0, y0 }, { (uint32_t)std::max(x1 - x0, 0), (uint32_t)std::max(y1 - y0, 0) } };
}

VkRect2D vk_glass_both(const VkRect2D &a, const VkRect2D &b) {
    if (!a.extent.width || !a.extent.height) return b;
    if (!b.extent.width || !b.extent.height) return a;
    const int32_t x = std::min(a.offset.x, b.offset.x), y = std::min(a.offset.y, b.offset.y);
    const int32_t x1 = std::max(a.offset.x + (int32_t)a.extent.width, b.offset.x + (int32_t)b.extent.width);
    const int32_t y1 = std::max(a.offset.y + (int32_t)a.extent.height, b.offset.y + (int32_t)b.extent.height);
    return { { x, y }, { (uint32_t)(x1 - x), (uint32_t)(y1 - y) } };
}

std::vector<bool> vk_glass_new_pictures(const dai_renderer *r, const dai_render_instance *inst,
                                        const std::vector<uint32_t> &order, const Mat4 &viewproj) {
    std::vector<bool> fresh(order.size(), false);
    std::vector<ScreenBox> drawn;       // since the last picture
    int left = MOST_NEW_PICTURES;
    for (size_t i = 0; i < order.size() && left > 0; ++i) {
        const ScreenBox box = box_of(r, inst[order[i]], viewproj);
        if (vk_glass_bends(r, inst[order[i]]) &&
            std::any_of(drawn.begin(), drawn.end(), [&](const ScreenBox &b) { return box.covers(b); })) {
            fresh[i] = true;
            drawn.clear();
            --left;
        }
        drawn.push_back(box);
    }
    return fresh;
}
