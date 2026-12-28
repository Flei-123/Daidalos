// Which glass bends light, and when one pane has to show another one behind it.
#include "rhi_vulkan_glass.hpp"

#include "dai_vecmath.hpp"

#include <algorithm>
#include <cmath>

namespace {

// Each costs a copy of the frame. What stands in front of even more glass covers it.
const int MOST_NEW_PICTURES = 3;
const float TOUCHING = 0.004f;      // of half the picture: neighbours share an edge, they do not cover each other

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

bool vk_glass_bends(const dai_renderer *r, const dai_render_instance &in) {
    const MaterialPush &p = look_of(r, in);
    const float roughness = p.scalars[1] * (in.roughness > 0.0f ? in.roughness : 1.0f);
    return p.scalars[3] > 0.0f && (p.nature[0] > 0.0f || roughness > CLEAR_ROUGHNESS || vk_glass_worn(r, in));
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
