#include "rhi_vulkan_caster_trace.hpp"
#include "rhi_vulkan.hpp"

#include <algorithm>
#include <cmath>

namespace {

float length(float x, float y, float z) { return std::sqrt(x * x + y * y + z * z); }
float largest(const dai_vec3 &v) { return std::max({ v.x, v.y, v.z, 1e-6f }); }

// The farthest any point inside the sphere around the caster has come.
float moved(const CasterPose &a, const CasterPose &b) {
    const float way = length(a.at.x - b.at.x, a.at.y - b.at.y, a.at.z - b.at.z);
    const dai_quat &p = a.turn, &q = b.turn;
    // q and -q are the same turn; the chord between the nearer two is half the angle
    const float side = p.x * q.x + p.y * q.y + p.z * q.z + p.w * q.w < 0 ? -1.0f : 1.0f;
    const float x = p.x - side * q.x, y = p.y - side * q.y, z = p.z - side * q.z, w = p.w - side * q.w;
    const float turned = 2.0f * std::sqrt(x * x + y * y + z * z + w * w);
    const float grown = length(a.scale.x - b.scale.x, a.scale.y - b.scale.y, a.scale.z - b.scale.z) / largest(a.scale);
    return way + a.radius * (turned + grown);
}

float moved(const BonePose &a, const BonePose &b) {
    float turned = 0, way = 0;
    for (int i = 0; i < 16; ++i) {
        const float d = a.matrix[i] - b.matrix[i];
        (i < 12 ? turned : way) += d * d;
    }
    return a.scale * (std::sqrt(way) + a.reach * std::sqrt(turned));
}

void trace_bones(CasterTrace *trace, const dai_render_instance &in, float radius, const float *joints, size_t floats) {
    const float scale = largest(in.scale);
    for (size_t j = in.joint_offset; j < (size_t)in.joint_offset + in.joint_count && (j + 1) * 16 <= floats; ++j) {
        BonePose bone;
        std::copy_n(joints + j * 16, 16, bone.matrix);
        bone.reach = radius / scale;
        bone.scale = scale;
        trace->bones.push_back(bone);
    }
}

template <class Pose>
bool all_near(const std::vector<Pose> &drawn, const std::vector<Pose> &now, float slack) {
    return std::equal(drawn.begin(), drawn.end(), now.begin(), now.end(),
                      [slack](const Pose &a, const Pose &b) { return moved(a, b) <= slack; });
}

} // namespace

// Not color, glow, roughness or the light map: a blinking lamp throws the same shadow.
void vk_trace_caster(CasterTrace *trace, const dai_render_instance &in, uint32_t mesh_version, float radius,
                     const float *joints, size_t joint_floats, uint64_t face) {
    const uint32_t which[] = { in.mesh, mesh_version, in.material, in.flags, in.joint_count };
    const float form[] = { in.param, in.uv_scale.x, in.uv_scale.y, in.uv_offset.x, in.uv_offset.y };
    trace->exact = vk_hash(form, sizeof(form), vk_hash(which, sizeof(which), vk_hash(&face, sizeof(face), trace->exact)));
    trace->poses.push_back({ in.position, in.rotation, in.scale, radius });
    trace_bones(trace, in, radius, joints, joint_floats);
}

bool vk_same_casters(const CasterTrace &drawn, const CasterTrace &now, float slack) {
    return drawn.exact == now.exact && all_near(drawn.poses, now.poses, slack) && all_near(drawn.bones, now.bones, slack);
}
