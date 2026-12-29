// Properties of the running scene for a director (staging.hpp).
#include "game_state.hpp"
#include "staging.hpp"
#include "dai_prelude.h"

#include <cmath>
#include <cstring>

#define DAI_PROPS_DOC daigame::state().doc
#include "dai_props_host.inl"

namespace daigame {

PropertyKind read_property(dai_node node, const std::string &path, float out[3], std::string *word) {
    dai_node_desc record{};
    if (!state().doc || dai_doc_get(state().doc, node, &record) != DAI_OK) return PropertyKind::NONE;
    const char *name = path.c_str();
    double xyz[3] = { 0, 0, 0 };
    if (comp_transform_vec(name)) {
        comp_get_vec(node, name, xyz);
        for (int i = 0; i < 3; ++i) out[i] = (float)xyz[i];
        return PropertyKind::VECTOR;
    }
    if (path == "material") {
        if (word) *word = comp_get_str(node, name);
        return PropertyKind::WORD;
    }
    const PropRef ref = prop_ref(record, name);
    if (ref.kind == P_NUM) {
        out[0] = (float)comp_get_num(node, name, 0);
        return PropertyKind::NUMBER;
    }
    if (ref.kind == P_VEC) {
        comp_get_vec(node, name, xyz);
        for (int i = 0; i < 3; ++i) out[i] = (float)xyz[i];
        return PropertyKind::VECTOR;
    }
    if (ref.kind != P_STR) return PropertyKind::NONE;
    if (word) *word = ref.str;
    return PropertyKind::WORD;
}

void write_property(dai_node node, const std::string &path, const float value[3]) {
    const double xyz[3] = { value[0], value[1], value[2] };
    dai_node_desc record{};
    if (!state().doc || dai_doc_get(state().doc, node, &record) != DAI_OK) return;
    const int transform = comp_transform_vec(path.c_str());
    // bodies move with the node, which writing the document alone would not do
    if (transform == 1) {
        const dai_vec3 pos{ value[0], value[1], value[2] };
        live_set_transform(node, &pos, nullptr);
    } else if (transform == 2) {
        const float degrees[3] = { value[0], value[1], value[2] };
        const dai_quat rotation = dai_euler_to_quat(degrees);
        live_set_transform(node, nullptr, &rotation);
    } else if (prop_ref(record, path.c_str()).kind == P_VEC) {
        comp_set_vec(node, path.c_str(), xyz);
    } else {
        comp_set_num(node, path.c_str(), value[0]);
    }
}

void write_property_word(dai_node node, const std::string &path, const std::string &word) {
    comp_set_str(node, path.c_str(), word.c_str());
    if (path == "material") state().materials.stale = true;
}

void aim_node(dai_node node, const float point[3]) {
    dai_node_desc record{};
    if (!state().doc || dai_doc_get(state().doc, node, &record) != DAI_OK) return;
    dai_vec3 position{}, scale{ 1, 1, 1 };
    dai_quat turn{ 0, 0, 0, 1 };
    dai_doc_world_transform(state().doc, node, &position, &turn, &scale);
    live_transform(node, &position, nullptr);
    dai_vec3 toward{ point[0] - position.x, point[1] - position.y, point[2] - position.z };
    // the node stores its rotation below its parent, so aim in that frame
    dai_quat parent{ 0, 0, 0, 1 };
    if (record.parent) dai_doc_world_transform(state().doc, record.parent, &position, &parent, &scale);
    toward = rotate(dai_quat{ -parent.x, -parent.y, -parent.z, parent.w }, toward);
    const float length = std::sqrt(toward.x * toward.x + toward.y * toward.y + toward.z * toward.z);
    if (length < 1e-5f) return;
    const float degrees_per_radian = 57.2957795f;
    const float degrees[3] = { std::asin(toward.y / length) * degrees_per_radian,
                               std::atan2(-toward.x, -toward.z) * degrees_per_radian, 0 };
    const dai_quat rotation = dai_euler_to_quat(degrees);     // yaw over pitch
    live_set_transform(node, nullptr, &rotation);
}

void paint_materials() { apply_materials(state().sync_changed); }

void show_changes() {
    State &g = state();
    if (g.sync && dai_doc_sync_apply(g.sync) != 0) g.sync_changed = true;
}

}  // namespace daigame
