// Skinned models posed at a time of one of their clips. A posed node is taken
// out of the scene's own instances and drawn from its model with joints.
#include "game_state.hpp"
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

bool set_pose(dai_node node, const std::string &clip, float seconds) {
    State &g = state();
    dai_node_desc record{};
    if (!g.doc || dai_doc_get(g.doc, node, &record) != DAI_OK) return false;
    dai_model *model = model_of(record);
    const int index = model ? clip_of(model, clip) : -1;
    if (index < 0 || !dai_model_get_info(model).joints) return false;
    ScenePose &pose = g.poses[node];
    pose.clip = index;
    pose.seconds = seconds;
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

void hide_posed_nodes() {
    pose_faces(model_of);
    for (const auto &pose : state().poses) hide(pose.first, true);
}

namespace {

// What all copies of a frame share: their joints and the weights of their faces.
struct Bodies {
    std::vector<float> joints, faces;
    double moment = 0;
};

// One skinned or still copy of a model into the instances; its joints join the frame's.
// `node`: whose face it wears, 0 for one of a crowd.
uint32_t add_copy(dai_model *model, const dai_node_desc &r, int clip, float seconds, dai_vec3 position, dai_quat rotation,
                  float scale, uint32_t count, Bodies *bodies, dai_node node = 0) {
    std::vector<float> *joints = &bodies->joints;
    State &g = state();
    const uint32_t base = (uint32_t)joints->size() / 16, wanted = dai_model_get_info(model).joints;
    joints->resize(joints->size() + (size_t)wanted * 16);
    const uint32_t face = node && daiface::has_face(model) ? (uint32_t)bodies->faces.size() + 1 : 0;
    if (face) {
        const daiface::Played played = play_face(node, r, model, clip, seconds, { position, rotation, scale }, bodies->moment);
        bodies->faces.insert(bodies->faces.end(), played.weights.begin(), played.weights.end());
        dai_model_pose_local(model, played.trs.data(), (uint32_t)(played.trs.size() / 10), joints->data() + (size_t)base * 16, wanted);
    } else if (wanted) {
        dai_model_pose(model, clip, seconds, joints->data() + (size_t)base * 16, wanted);
    }
    dai_render_instance *parts = g.instances.data() + count;
    const uint32_t n = dai_model_instances(model, parts, MAX_PARTS, position, rotation, scale);
    for (uint32_t i = 0; i < n; ++i) {
        parts[i].flags |= dai_node_render_flags(&r);
        if (parts[i].joint_count) parts[i].joint_offset += base;
        parts[i].face = face;
    }
    return n;
}

uint32_t add_walkers(uint32_t count, Bodies *bodies) {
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
            count += add_copy(model, r, clip, w.walked + w.phase * length, w.position, turn, r.scale.x, count, bodies);
        }
    }
    return count;
}

}  // namespace

uint32_t add_posed_models(uint32_t count, float alpha) {
    State &g = state();
    if (g.poses.empty() && g.run.swarms.empty()) return count;
    Bodies bodies;
    bodies.moment = land_seconds(since_tick(alpha));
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
        const uint32_t n = add_copy(model, record, pose.second.clip, pose.second.seconds, position, rotation, scale.x, count, &bodies, pose.first);
        pose.second.first = count;
        pose.second.count = n;
        count += n;
    }
    count = add_walkers(count, &bodies);
    if (!bodies.joints.empty()) dai_render_joints(g.renderer, bodies.joints.data(), (uint32_t)bodies.joints.size() / 16);
    dai_render_faces(g.renderer, bodies.faces.data(), (uint32_t)bodies.faces.size());
    return count;
}

}  // namespace daigame
