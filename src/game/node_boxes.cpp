// How big a node of the running scene is and what room it takes (staging.hpp).
#include "game_state.hpp"
#include "staging.hpp"

#include <cmath>
#include <string>

namespace daigame {
namespace {

struct Place {
    dai_vec3 position{}, scale{ 1, 1, 1 };
    dai_quat rotation{ 0, 0, 0, 1 };
};

Place place_of(dai_node node) {
    Place p;
    dai_doc_world_transform(state().doc, node, &p.position, &p.rotation, &p.scale);
    shown_transform(node, &p.position, &p.rotation);
    return p;
}

// The clip a model is posed in and its moment; -1 = as it was made.
void pose_of(dai_node node, int *clip, float *seconds) {
    const auto posed = state().poses.find(node);
    *clip = posed == state().poses.end() ? -1 : posed->second.clip;
    *seconds = posed == state().poses.end() ? 0 : posed->second.seconds;
}

NodeBox box_between(const Place &p, dai_vec3 lo, dai_vec3 hi) {
    const dai_vec3 turned = rotate(p.rotation, { (lo.x + hi.x) * 0.5f * p.scale.x, (lo.y + hi.y) * 0.5f * p.scale.y,
                                                 (lo.z + hi.z) * 0.5f * p.scale.z });
    return { { p.position.x + turned.x, p.position.y + turned.y, p.position.z + turned.z },
             p.rotation,
             { std::fabs((hi.x - lo.x) * 0.5f * p.scale.x), std::fabs((hi.y - lo.y) * 0.5f * p.scale.y),
               std::fabs((hi.z - lo.z) * 0.5f * p.scale.z) } };
}

bool model_box(dai_node node, NodeBox *out) {
    dai_model *model = node_model(node);
    if (!model) return false;
    const dai_model_info info = dai_model_get_info(model);
    dai_vec3 lo = info.bounds_min, hi = info.bounds_max;
    int clip = -1;
    float seconds = 0;
    pose_of(node, &clip, &seconds);
    if (clip >= 0) dai_model_pose_bounds(model, clip, seconds, &lo, &hi);
    *out = box_between(place_of(node), lo, hi);
    return true;
}

}  // namespace

bool node_box(dai_node node, NodeBox *out) {
    State &g = state();
    dai_node_desc record{};
    if (!g.doc || dai_doc_get(g.doc, node, &record) != DAI_OK || record.hidden) return false;
    if (dai_node_is_land(&record)) return land_box(node, &out->centre, &out->half);
    if (record.asset[0]) return model_box(node, out);
    if (!record.blockout && record.no_body && record.no_collider) return false;     // a place, not a thing
    const Place p = place_of(node);
    const dai_vec3 b = record.blockout_size;
    const dai_vec3 half = record.blockout ? dai_vec3{ b.x * 0.5f, b.y * 0.5f, b.z * 0.5f } : record.half_extent;
    *out = { p.position, p.rotation, { std::fabs(half.x), std::fabs(half.y), std::fabs(half.z) } };
    return true;
}

std::vector<NodeBox> node_boxes(dai_node node) {
    NodeBox whole;
    if (!node_box(node, &whole)) return {};
    dai_model *model = node_model(node);
    std::vector<dai_model_box> joints(model ? dai_model_get_info(model).joints : 0);
    if (joints.empty()) return { whole };
    int clip = -1;
    float seconds = 0;
    pose_of(node, &clip, &seconds);
    const Place p = place_of(node);
    joints.resize(dai_model_pose_boxes(model, clip, seconds, p.position, p.rotation, p.scale.x, joints.data(),
                                       (uint32_t)joints.size()));
    std::vector<NodeBox> out;
    for (const dai_model_box &j : joints) out.push_back({ j.centre, j.rotation, j.half });
    return out.empty() ? std::vector<NodeBox>{ whole } : out;
}

}  // namespace daigame
