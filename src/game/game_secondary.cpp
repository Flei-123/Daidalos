#include "secondary.hpp"

#include "game_state.hpp"

namespace daigame {
namespace {

void set_up(Secondary *s, const dai_model *model) {
    *s = Secondary();
    s->model = model;
    s->skeleton = skeleton_of(model);
    s->springs = daifigure::spring_rig(s->skeleton, [model](int node) { return dai_model_node_radius(model, (uint32_t)node); });
    s->spine = spine_of(s->skeleton);
}

void step_node(dai_node node, const ScenePose &shown, float dt) {
    State &g = state();
    dai_model *model = nullptr;
    Stand stand{};
    std::vector<float> trs;
    if (!tick_pose(node, shown, &model, &stand, &trs)) return;
    Secondary &s = g.secondary[node];
    if (s.model != model) set_up(&s, model);
    if (s.springs.empty() && s.spine < 0) return;
    s.root = { stand.position, stand.rotation, stand.scale };
    daifigure::Pose pose{ std::move(trs) };
    daifigure::lean_step(s.root, dt, &s.lean);
    daifigure::lean_apply(s.skeleton, s.lean, s.spine, &pose);
    daifigure::spring_step(s.springs, s.skeleton, pose, s.root, dt, &s.swing);
    s.tick_seconds = dt;
}

}  // namespace

// The state outlives clear_poses(): a film clears and sets the poses before every tick.
void update_secondary(double dt) {
    State &g = state();
    for (auto it = g.secondary.begin(); it != g.secondary.end();)
        it = g.poses.count(it->first) ? std::next(it) : g.secondary.erase(it);
    for (const auto &pose : g.poses) step_node(pose.first, pose.second, (float)dt);
}

bool has_secondary(dai_node node) {
    const auto found = state().secondary.find(node);
    return found != state().secondary.end() && (found->second.spine >= 0 || !found->second.springs.empty());
}

void lay_secondary(dai_node node, std::vector<float> *trs) {
    const Secondary &s = state().secondary.at(node);
    if (trs->size() != s.skeleton.parents.size() * 10) return;
    daifigure::Pose pose{ std::move(*trs) };
    daifigure::lean_apply(s.skeleton, s.lean, s.spine, &pose);
    daifigure::spring_apply(s.springs, s.swing, &pose);
    *trs = std::move(pose.trs);
}

bool push_body(dai_node node, dai_vec3 velocity) {
    if (!has_secondary(node)) return false;
    Secondary &s = state().secondary.at(node);
    daifigure::spring_push(&s.swing, velocity, s.tick_seconds);
    daifigure::lean_push(&s.lean, s.root, velocity);
    return true;
}

}  // namespace daigame
