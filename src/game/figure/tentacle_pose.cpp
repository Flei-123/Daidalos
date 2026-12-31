// Between the skeleton of a model and the points of its chain.
#include "tentacle.hpp"

#include "../pose_mix.hpp"

#include "dai_vecmath.hpp"

namespace daigame {
namespace {

using namespace daifigure;

Pose rest_pose(dai_model *model, size_t nodes) {
    Pose pose;
    pose.trs.resize(nodes * 10);
    dai_model_sample(model, -1, 0, pose.trs.data(), (uint32_t)nodes);
    return pose;
}

float joint_radius(const dai_model *model, int node) { return dai_model_node_radius(model, (uint32_t)node); }

void find_chain(const Skeleton &skeleton, const std::string &prefix, std::vector<int> *chain) {
    for (int i = 0;; ++i) {
        const int node = skeleton.find(prefix + std::to_string(i));
        if (node < 0) return;
        chain->push_back(node);
    }
}

// A model that does not say how thick it is gets a taper.
float radius_at(const Tentacle &t, const dai_model *model, size_t i, float scale, float root, float tip) {
    const float u = (float)i / (t.chain.size() - 1);
    if (root > 0) return root + (tip - root) * u;
    const float own = joint_radius(model, t.chain[i]) * scale;
    return own > 0 ? own : scale * (0.1f - 0.08f * u);
}

}  // namespace

bool build_tentacle(dai_model *model, const std::string &prefix, float scale, float root_radius, float tip_radius,
                    Tentacle *out) {
    *out = Tentacle();
    out->model = model;
    out->prefix = prefix;
    out->skeleton = skeleton_of(model);
    const uint32_t nodes = (uint32_t)out->skeleton.names.size();
    find_chain(out->skeleton, prefix, &out->chain);
    if (out->chain.size() < 2) return false;
    const Pose rest = rest_pose(model, nodes);
    for (size_t i = 0; i < out->chain.size(); ++i) {
        out->shape.radius.push_back(radius_at(*out, model, i, scale, root_radius, tip_radius));
        if (!i) continue;
        const dai_vec3 a = placed(out->skeleton, rest, out->chain[i - 1]).position;
        const dai_vec3 b = placed(out->skeleton, rest, out->chain[i]).position;
        out->shape.length.push_back(length(sub(b, a)) * scale);
    }
    // It grows out of a floor or a wall: near the root the ball is no wider than the arm is long there.
    float along = 0;
    for (size_t i = 1; i < out->shape.radius.size(); ++i) {
        along += out->shape.length[i - 1];
        out->shape.radius[i] = std::min(out->shape.radius[i], 0.7f * along);
    }
    out->shape.max_bend = tentacle_bend(out->shape.length.size());
    return true;
}

daifigure::Base tentacle_base(const Tentacle &t, dai_vec3 position, dai_quat rotation, float scale) {
    const Pose rest = rest_pose(const_cast<dai_model *>(t.model), t.skeleton.names.size());
    const dai_vec3 root = placed(t.skeleton, rest, t.chain[0]).position;
    const dai_vec3 next = placed(t.skeleton, rest, t.chain[1]).position;
    Base base;
    base.position = add(position, daimath::rotate(rotation, scaled(root, scale)));
    base.along = unit(daimath::rotate(rotation, sub(next, root)), { 0, 1, 0 });
    const dai_vec3 across = daimath::rotate(rotation, { 1, 0, 0 });
    base.side = unit(sub(across, scaled(base.along, dot(across, base.along))), daimath::rotate(rotation, { 0, 0, 1 }));
    return base;
}

void tentacle_pose(dai_model *model, const Tentacle &t, dai_quat rotation, std::vector<float> *trs) {
    Pose pose = rest_pose(model, t.skeleton.names.size());
    if (t.state.point.size() == t.chain.size()) {
        const dai_quat inverse = daimath::conjugate(rotation);
        // Root to tip with the shortest turn each: the skin never twists about the arm.
        for (size_t i = 0; i + 1 < t.chain.size(); ++i) {
            const int joint = t.chain[i], parent = t.skeleton.parents[joint];
            const Placed at = placed(t.skeleton, pose, joint);
            const dai_vec3 now = sub(placed(t.skeleton, pose, t.chain[i + 1]).position, at.position);
            const dai_vec3 wanted = daimath::rotate(inverse, sub(t.state.point[i + 1], t.state.point[i]));
            const dai_quat turned = daimath::qmul(turn_from_to(now, wanted), at.rotation);
            const dai_quat above = parent < 0 ? dai_quat{ 0, 0, 0, 1 } : placed(t.skeleton, pose, parent).rotation;
            // Down a long chain the rounding error doubles with every joint; unnormalised it ends in infinity.
            pose.set_rotation(joint, normalised(daimath::qmul(daimath::conjugate(above), turned)));
        }
    }
    *trs = std::move(pose.trs);
}

}  // namespace daigame
