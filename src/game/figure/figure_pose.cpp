#include "figure.hpp"

#include "../game_state.hpp"

#include <cstring>

namespace daigame {
namespace {

using namespace daifigure;

const float LOOK_LIMIT = 1.2f;              // rad, further round the neck does not turn
const float PELVIS_DROP = 0.3f;            // m the hips come down for a long step
const float HALF_TURN = 3.14159265f;        // models look along +Z, nodes along -Z

Skeleton skeleton_of(const dai_model *model) {
    Skeleton s;
    const uint32_t count = dai_model_hierarchy_count(model);
    for (uint32_t i = 0; i < count; ++i) {
        const char *name = "";
        int32_t parent = -1;
        dai_model_hierarchy_node(model, i, &name, &parent);
        s.names.push_back(name);
        s.parents.push_back(parent);
    }
    return s;
}

int clip_index(const dai_model *model, const std::string &name) {
    for (uint32_t i = 0; i < dai_model_animation_count(model); ++i)
        if (name == dai_model_animation_at(model, i).name) return (int)i;
    return -1;
}

Pose sample(dai_model *model, int clip, float time, size_t nodes) {
    Pose pose;
    pose.trs.resize(nodes * 10);
    dai_model_sample(model, clip, time, pose.trs.data(), (uint32_t)nodes);
    return pose;
}

void reach_limb(const Skeleton &s, Pose *pose, int root, int mid, int end, dai_vec3 target, dai_vec3 fallback) {
    // Bend the way the clip already bends the joint.
    const dai_vec3 a = placed(s, *pose, root).position, b = placed(s, *pose, mid).position,
                   c = placed(s, *pose, end).position;
    dai_vec3 bend = sub(b, scaled(add(a, c), 0.5f));
    if (length(bend) < 0.02f) bend = fallback;
    reach(s, pose, root, mid, end, target, bend);
}

}  // namespace

dai_vec3 FigureFrame::local(dai_vec3 w) const {
    return scaled(daimath::rotate(daimath::conjugate(rotation), sub(w, position)), 1 / scale);
}
dai_vec3 FigureFrame::world(dai_vec3 m) const { return add(position, daimath::rotate(rotation, scaled(m, scale))); }

FigureFrame figure_frame(dai_node node, const Figure &figure) {
    dai_vec3 position{}, scale{ 1, 1, 1 };
    dai_quat rotation{ 0, 0, 0, 1 };
    dai_doc_world_transform(state().doc, node, &position, &rotation, &scale);
    live_transform(node, &position, &rotation);
    const dai_quat turn{ 0, std::sin(HALF_TURN / 2), 0, std::cos(HALF_TURN / 2) };
    position.y += figure.origin;
    return { position, daimath::qmul(rotation, turn), scale.x };
}

bool figure_pose(dai_model *model, const Figure &figure, const FigureFrame &frame, Skeleton *s, Pose *pose) {
    *s = skeleton_of(model);
    if (s->names.empty()) return false;
    const size_t nodes = s->names.size();
    *pose = sample(model, clip_index(model, figure.clip), figure.time, nodes);
    const int upper = s->find(figure.upper_from), upper_clip = clip_index(model, figure.upper_clip);
    if (upper >= 0 && upper_clip >= 0) layer(*s, pose, sample(model, upper_clip, figure.time, nodes), upper);

    std::vector<Reach> legs;
    for (size_t i = 0; i < figure.legs.size() && i < figure.gait.limbs.size(); ++i) {
        const FigureLimb &limb = figure.legs[i];
        const int root = s->find(limb.root), mid = s->find(limb.mid), end = s->find(limb.end);
        if (root < 0 || mid < 0 || end < 0) continue;
        dai_vec3 target = figure.mode != Limbs::walking && i < figure.held_feet.size() ? figure.held_feet[i] : figure.gait.foot(i);
        target.y += figure.sole;
        legs.push_back({ root, mid, end, frame.local(target) });
    }
    if (figure.mode == Limbs::walking) settle(*s, pose, legs, PELVIS_DROP);
    for (const Reach &leg : legs) reach_limb(*s, pose, leg.root, leg.mid, leg.end, leg.target, { 0, 0, 1 });
    for (size_t i = 0; i < figure.hands.size() && i < figure.hand_targets.size(); ++i)
    {
        const FigureLimb &limb = figure.hands[i];
        const int root = s->find(limb.root), mid = s->find(limb.mid), end = s->find(limb.end);
        if (root >= 0 && mid >= 0 && end >= 0)
            reach_limb(*s, pose, root, mid, end, frame.local(figure.hand_targets[i]), { 0, 0, -1 });
    }
    const int head = s->find(figure.head);
    if (head >= 0 && figure.looking) look(*s, pose, head, frame.local(figure.look_at), { 0, 0, 1 }, LOOK_LIMIT);
    return true;
}

}  // namespace daigame
