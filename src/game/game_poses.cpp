// Skinned models posed at a time of one of their clips. A posed node is taken
// out of the scene's own instances and drawn from its model with joints.
#include "game_state.hpp"
#include "staging.hpp"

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
    for (const auto &pose : state().poses) hide(pose.first, true);
}

uint32_t add_posed_models(uint32_t count) {
    State &g = state();
    if (g.poses.empty()) return count;
    std::vector<float> joints;
    for (auto &pose : g.poses) {
        pose.second.count = 0;
        dai_node_desc record{};
        if (dai_doc_get(g.doc, pose.first, &record) != DAI_OK || record.hidden) continue;
        dai_model *model = model_of(record);
        if (!model || count + MAX_PARTS > g.instances.size()) continue;
        const uint32_t base = (uint32_t)joints.size() / 16;
        const uint32_t wanted = dai_model_get_info(model).joints;
        joints.resize(joints.size() + (size_t)wanted * 16);
        dai_model_pose(model, pose.second.clip, pose.second.seconds, joints.data() + (size_t)base * 16, wanted);
        dai_vec3 position{}, scale{ 1, 1, 1 };
        dai_quat rotation{ 0, 0, 0, 1 };
        dai_doc_world_transform(g.doc, pose.first, &position, &rotation, &scale);
        live_transform(pose.first, &position, &rotation);
        dai_render_instance *parts = g.instances.data() + count;
        const uint32_t n = dai_model_instances(model, parts, MAX_PARTS, position, rotation, scale.x);
        for (uint32_t i = 0; i < n; ++i)
            if (parts[i].joint_count) parts[i].joint_offset += base;
        pose.second.first = count;
        pose.second.count = n;
        count += n;
    }
    if (!joints.empty()) dai_render_joints(g.renderer, joints.data(), (uint32_t)joints.size() / 16);
    return count;
}

}  // namespace daigame
