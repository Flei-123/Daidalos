// Skinned models posed at a time of one of their clips. A posed node is taken
// out of the scene's own instances and drawn from its model with joints.
#include "game_state.hpp"
#include "secondary.hpp"
#include "staging.hpp"

#include "dai_morph.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace daigame {
namespace {

const uint32_t MAX_PARTS = 64;

dai_model *model_of(const dai_node_desc &record) {
    const std::string asset = record.asset;
    const auto found = state().models.find("assets/" + asset.substr(0, asset.find('#')));
    return found == state().models.end() ? nullptr : found->second;
}

int clip_of(const dai_model *model, const std::string &name) {
    for (uint32_t i = 0; i < dai_model_animation_count(model); ++i) {
        const dai_animation_info info = dai_model_animation_at(model, i);
        if (name == info.name) return (int)i;
    }
    return -1;
}

void hide(dai_node node, bool hidden) {
    const dai_entity entity = dai_doc_sync_entity(state().sync, node);
    if (entity) dai_scene_set_visible(state().scene, entity, hidden ? 0 : 1);
}

}  // namespace

dai_model *node_model(dai_node node) {
    dai_node_desc record{};
    return state().doc && dai_doc_get(state().doc, node, &record) == DAI_OK ? model_of(record) : nullptr;
}

bool set_pose(dai_node node, const std::string &clip, float seconds) {
    State &g = state();
    dai_node_desc record{};
    if (!g.doc || dai_doc_get(g.doc, node, &record) != DAI_OK) return false;
    dai_model *model = model_of(record);
    const int index = model ? clip_of(model, clip) : -1;
    if (!model || !dai_model_get_info(model).joints) return false;
    if (index < 0 && !g.run.figures.count(node) && !g.run.tentacles.count(node)) return false;
    ScenePose &pose = g.poses[node];
    pose.clip = index;
    pose.seconds = seconds;
    pose.mix = ClipMix();
    pose.timed = false;
    pose.paced = false;
    return true;
}

bool fade_from(dai_node node, const std::string &clip, float from_at, float to_at, float since, float length) {
    const auto posed = state().poses.find(node);
    const dai_model *model = posed == state().poses.end() ? nullptr : node_model(node);
    const int index = model ? clip_of(model, clip) : -1;
    if (index < 0) return false;
    posed->second.mix.from = index;
    posed->second.mix.from_at = std::max(0.0f, from_at);
    posed->second.mix.to_at = std::max(0.0f, to_at);
    posed->second.mix.since = since;
    posed->second.mix.length = length;
    return true;
}

bool set_upper(dai_node node, const std::string &clip, float seconds) {
    const auto posed = state().poses.find(node);
    const dai_model *model = posed == state().poses.end() ? nullptr : node_model(node);
    const int index = model ? clip_of(model, clip) : -1;
    if (index < 0 || !has_upper_body(model)) return false;
    posed->second.mix.upper = index;
    posed->second.mix.upper_seconds = seconds;
    return true;
}

void keep_clip_time(dai_node node) {
    const auto posed = state().poses.find(node);
    if (posed != state().poses.end()) posed->second.timed = true;
}

void keep_clip_pace(dai_node node) {
    const auto posed = state().poses.find(node);
    if (posed != state().poses.end()) posed->second.paced = true;
}

float clip_travel(dai_node node, const std::string &clip) {
    dai_model *model = node_model(node);
    return model ? travel_speed(model, clip_of(model, clip)) : 0;
}

bool can_speak(dai_node node) {
    dai_node_desc record{};
    if (!state().doc || dai_doc_get(state().doc, node, &record) != DAI_OK) return false;
    const dai_model *model = model_of(record);
    for (uint32_t i = 0; model && i < dai_model_shape_count(model); ++i)
        if (std::strcmp(dai_model_shape_name(model, i), "viseme_aa") == 0) return true;
    return false;
}

bool joint_position(dai_node node, const std::string &joint, dai_vec3 *out) {
    State &g = state();
    dai_node_desc record{};
    if (!g.doc || dai_doc_get(g.doc, node, &record) != DAI_OK) return false;
    dai_model *model = model_of(record);
    const auto posed = g.poses.find(node);
    float at[3];
    if (!model || !dai_model_node_position(model, joint.c_str(), posed == g.poses.end() ? -1 : posed->second.clip,
                                           posed == g.poses.end() ? 0 : posed->second.seconds, at))
        return false;
    dai_vec3 position{}, scale{ 1, 1, 1 };
    dai_quat rotation{ 0, 0, 0, 1 };
    dai_doc_world_transform(g.doc, node, &position, &rotation, &scale);
    shown_transform(node, &position, &rotation);
    const dai_vec3 turned = rotate(rotation, dai_vec3{ at[0] * scale.x, at[1] * scale.x, at[2] * scale.x });
    *out = dai_vec3{ position.x + turned.x, position.y + turned.y, position.z + turned.z };
    return true;
}

float clip_seconds(dai_node node, const std::string &clip) {
    dai_node_desc record{};
    if (!state().doc || dai_doc_get(state().doc, node, &record) != DAI_OK) return 0;
    const dai_model *model = model_of(record);
    const int index = model ? clip_of(model, clip) : -1;
    return index < 0 ? 0 : dai_model_animation_at(model, (uint32_t)index).duration;
}

void clear_poses() {
    State &g = state();
    for (const auto &pose : g.poses) hide(pose.first, false);
    g.poses.clear();
}

void clear_pose(dai_node node) {
    if (state().poses.erase(node)) hide(node, false);
}

void hide_posed_nodes() {
    pose_faces(model_of);
    for (const auto &pose : state().poses) hide(pose.first, true);
}

namespace {

// The pose of a node before its joints are known: its clip, then what the feet, hands and
// head of a kit.figure do, then what its face adds.
struct Posing {
    dai_model *model;
    const dai_node_desc &record;
    dai_node node;              // 0 = one of a crowd: neither figure nor face
    int clip;
    float seconds;
    double moment;              // on the clock that faces live by
    Stand stand;
    ClipMix mix{};
};

// The figure's or tentacle's pose if it is one, else the clips mixed; empty when one clip says it all.
void moved_pose(Posing *p, std::vector<float> *trs) {
    const auto figure = state().run.figures.find(p->node);
    if (p->node && figure != state().run.figures.end()) {
        const FigureFrame frame = figure_frame(p->node, figure->second);
        daifigure::Skeleton skeleton;
        daifigure::Pose pose;
        if (figure_pose(p->model, figure->second, frame, &skeleton, &pose)) {
            *trs = std::move(pose.trs);
            p->stand = { frame.position, frame.rotation, p->stand.scale };
        }
    }
    else if (p->node && state().run.tentacles.count(p->node))
        tentacle_pose(p->model, state().run.tentacles.at(p->node), p->stand.rotation, trs);
    else if (p->node && walk_pose(p->node, p->model, p->clip, p->stand, &p->seconds, &p->mix, p->moment, trs)) return;
    if (trs->empty() && p->mix.needed()) mixed_sample(p->model, p->clip, p->seconds, p->mix, trs);
}

void sample_clip(const Posing &p, std::vector<float> *trs) {
    trs->resize((size_t)dai_model_hierarchy_count(p.model) * 10);
    dai_model_sample(p.model, p.clip, p.seconds, trs->data(), (uint32_t)(trs->size() / 10));
}

// Answers false if the clip says it all. `weights` stays empty without a face.
bool pose_by_hand(Posing *p, std::vector<float> *trs, std::vector<float> *weights) {
    moved_pose(p, trs);
    if (p->node && has_secondary(p->node)) {
        if (trs->empty()) sample_clip(*p, trs);
        lay_secondary(p->node, trs);
    }
    if (!p->node || !daiface::has_face(p->model)) return !trs->empty();
    if (trs->empty()) sample_clip(*p, trs);
    *weights = play_face(p->node, p->record, p->model, p->clip, p->seconds, p->stand, p->moment, trs);
    return true;
}

// One skinned or still copy of a model into the instances; its joints and the weights of
// its face join those of the frame.
uint32_t add_copy(Posing p, uint32_t count) {
    State &g = state();
    const uint32_t base = (uint32_t)(g.joints.size() / 16), wanted = dai_model_get_info(p.model).joints;
    g.joints.resize(g.joints.size() + (size_t)wanted * 16);
    float *joints = g.joints.data() + (size_t)base * 16;
    std::vector<float> trs, weights;
    if (pose_by_hand(&p, &trs, &weights)) dai_model_pose_local(p.model, trs.data(), (uint32_t)(trs.size() / 10), joints, wanted);
    else if (wanted) dai_model_pose(p.model, p.clip, p.seconds, joints, wanted);
    const uint32_t face = weights.empty() ? 0 : (uint32_t)g.face_weights.size() + 1;
    g.face_weights.insert(g.face_weights.end(), weights.begin(), weights.end());
    dai_render_instance *parts = g.instances.data() + count;
    const uint32_t n = dai_model_instances(p.model, parts, MAX_PARTS, p.stand.position, p.stand.rotation, p.stand.scale);
    for (uint32_t i = 0; i < n; ++i) {
        parts[i].flags |= dai_node_render_flags(&p.record);
        if (parts[i].joint_count) parts[i].joint_offset += base;
        parts[i].face = face;
    }
    return n;
}

uint32_t add_walkers(uint32_t count) {
    State &g = state();
    for (const auto &entry : g.run.swarms) {
        dai_node_desc r{};
        if (dai_doc_get(g.doc, entry.first, &r) != DAI_OK) continue;
        dai_model *model = model_of(r);
        if (!model) continue;
        const int walk = std::max(0, clip_of(model, r.swarm_clip)), idle = clip_of(model, r.swarm_idle);
        for (const Walker &w : entry.second.walkers) {
            if (count + MAX_PARTS > g.instances.size()) return count;
            const int clip = w.arrived && idle >= 0 ? idle : walk;
            const float length = dai_model_animation_count(model)
                                     ? dai_model_animation_at(model, (uint32_t)clip).duration : 0;
            const dai_quat turn{ 0, std::sin(w.yaw * 0.5f), 0, std::cos(w.yaw * 0.5f) };
            count += add_copy({ model, r, 0, clip, w.walked + w.phase * length, 0, { w.position, turn, r.scale.x } }, count);
        }
    }
    return count;
}

}  // namespace

bool tick_pose(dai_node node, const ScenePose &pose, dai_model **model, Stand *stand, std::vector<float> *trs) {
    State &g = state();
    const dai_node_desc *found = dai_doc_peek(g.doc, node);
    if (!found || found->hidden) return false;
    const dai_node_desc &record = *found;
    *model = model_of(record);
    if (!*model) return false;
    dai_vec3 position{}, scale{ 1, 1, 1 };
    dai_quat rotation{ 0, 0, 0, 1 };
    dai_doc_world_transform(g.doc, node, &position, &rotation, &scale);
    live_transform(node, &position, &rotation);
    Posing p{ *model, record, node, pose.clip, pose.seconds, land_seconds(0), { position, rotation, scale.x }, pose.mix };
    moved_pose(&p, trs);
    if (trs->empty()) sample_clip(p, trs);
    *stand = p.stand;
    return true;
}

void update_figure_motion(double dt) {
    update_gazes(model_of);
    update_walks(dt);
}

std::vector<dai_node> posed_nodes() {
    pose_faces(model_of);
    std::vector<dai_node> nodes;
    for (const auto &pose : state().poses) nodes.push_back(pose.first);
    return nodes;
}

bool posed_joints(dai_node node, double late, const std::vector<std::string> &names, std::vector<JointNow> *out) {
    State &g = state();
    const auto found = g.poses.find(node);
    dai_node_desc record{};
    if (found == g.poses.end() || dai_doc_get(g.doc, node, &record) != DAI_OK || record.hidden) return false;
    dai_model *model = model_of(record);
    if (!model) return false;
    dai_vec3 position{}, scale{ 1, 1, 1 };
    dai_quat rotation{ 0, 0, 0, 1 };
    dai_doc_world_transform(g.doc, node, &position, &rotation, &scale);
    shown_transform(node, &position, &rotation);
    const ScenePose &shown = found->second;
    Posing p{ model, record, node, shown.clip, shown.seconds, land_seconds(late), { position, rotation, scale.x }, shown.mix };
    std::vector<float> trs, weights;
    if (!pose_by_hand(&p, &trs, &weights)) sample_clip(p, &trs);
    const daifigure::Skeleton skeleton = skeleton_of(model);
    const daifigure::Pose pose{ std::move(trs) };
    out->assign(names.size(), JointNow());
    for (size_t i = 0; i < names.size(); ++i) {
        const int joint = skeleton.find(names[i]);
        if (joint < 0) continue;
        const daifigure::Placed at = daifigure::placed(skeleton, pose, joint);
        const dai_vec3 turned = rotate(p.stand.rotation, daimath::scaled(at.position, p.stand.scale));
        (*out)[i] = { true, at.position, at.rotation,
                      { p.stand.position.x + turned.x, p.stand.position.y + turned.y, p.stand.position.z + turned.z } };
    }
    return true;
}

bool posed_skin_matrices(dai_node node, std::vector<float> *matrices, dai_vec3 *position, dai_quat *rotation) {
    const auto posed = state().poses.find(node);
    if (posed == state().poses.end()) return false;
    dai_model *model = nullptr;
    Stand stand;
    std::vector<float> trs;
    if (!tick_pose(node, posed->second, &model, &stand, &trs)) return false;
    matrices->resize((size_t)dai_model_get_info(model).joints * 16);
    if (matrices->empty()) return false;
    dai_model_pose_local(model, trs.data(), (uint32_t)(trs.size() / 10), matrices->data(),
                         (uint32_t)(matrices->size() / 16));
    *position = stand.position;
    *rotation = stand.rotation;
    return true;
}

uint32_t add_posed_models(uint32_t count, float alpha) {
    State &g = state();
    g.joints.clear();
    g.face_weights.clear();
    const double moment = land_seconds(since_tick(alpha));
    for (auto &pose : g.poses) {
        pose.second.count = 0;
        dai_node_desc record{};
        if (dai_doc_get(g.doc, pose.first, &record) != DAI_OK || record.hidden) continue;
        dai_model *model = model_of(record);
        if (!model || count + MAX_PARTS > g.instances.size()) continue;
        dai_vec3 position{}, scale{ 1, 1, 1 };
        dai_quat rotation{ 0, 0, 0, 1 };
        dai_doc_world_transform(g.doc, pose.first, &position, &rotation, &scale);
        live_transform(pose.first, &position, &rotation);
        const uint32_t n = add_copy({ model, record, pose.first, pose.second.clip, pose.second.seconds, moment,
                                      { position, rotation, scale.x }, pose.second.mix }, count);
        pose.second.first = count;
        pose.second.count = n;
        count += n;
    }
    return add_walkers(count);
}

}  // namespace daigame
