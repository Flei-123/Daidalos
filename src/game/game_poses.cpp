// Skinned models posed at a time of one of their clips. A posed node is taken
// out of the scene's own instances and drawn from its model with joints.
#include "game_state.hpp"
#include "staging.hpp"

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
    if (index < 0 && !g.run.figures.count(node)) return false;
    ScenePose &pose = g.poses[node];
    pose.clip = index;
    pose.seconds = seconds;
    return true;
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

void hide_posed_nodes() {
    for (const auto &pose : state().poses) hide(pose.first, true);
}

namespace {

// The joints of a figure: its clip, then feet, hands and head.
bool figure_joints(dai_model *model, dai_node node, const Figure &figure, float *joints, uint32_t wanted,
                   dai_vec3 *position, dai_quat *rotation) {
    const FigureFrame frame = figure_frame(node, figure);
    daifigure::Skeleton skeleton;
    daifigure::Pose pose;
    if (!figure_pose(model, figure, frame, &skeleton, &pose)) return false;
    dai_model_pose_local(model, pose.trs.data(), (uint32_t)skeleton.names.size(), joints, wanted);
    *position = frame.position;
    *rotation = frame.rotation;
    return true;
}

// One skinned or still copy of a model into the instances; its joints join the frame's.
uint32_t add_copy(dai_model *model, const dai_node_desc &r, int clip, float seconds, dai_vec3 position, dai_quat rotation,
                  float scale, uint32_t count, std::vector<float> *joints, const Figure *figure = nullptr,
                  dai_node node = 0) {
    State &g = state();
    const uint32_t base = (uint32_t)joints->size() / 16, wanted = dai_model_get_info(model).joints;
    joints->resize(joints->size() + (size_t)wanted * 16);
    float *out = joints->data() + (size_t)base * 16;
    if (wanted && !(figure && figure_joints(model, node, *figure, out, wanted, &position, &rotation)))
        dai_model_pose(model, clip, seconds, out, wanted);
    dai_render_instance *parts = g.instances.data() + count;
    const uint32_t n = dai_model_instances(model, parts, MAX_PARTS, position, rotation, scale);
    for (uint32_t i = 0; i < n; ++i) {
        parts[i].flags |= dai_node_render_flags(&r);
        if (parts[i].joint_count) parts[i].joint_offset += base;
    }
    return n;
}

uint32_t add_walkers(uint32_t count, std::vector<float> *joints) {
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
            count += add_copy(model, r, clip, w.walked + w.phase * length, w.position, turn, r.scale.x, count, joints);
        }
    }
    return count;
}

}  // namespace

uint32_t add_posed_models(uint32_t count) {
    State &g = state();
    std::vector<float> &joints = g.joints;
    joints.clear();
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
        const auto figure = g.run.figures.find(pose.first);
        const uint32_t n = add_copy(model, record, pose.second.clip, pose.second.seconds, position, rotation, scale.x, count,
                                    &joints, figure == g.run.figures.end() ? nullptr : &figure->second, pose.first);
        pose.second.first = count;
        pose.second.count = n;
        count += n;
    }
    return add_walkers(count, &joints);
}

}  // namespace daigame
