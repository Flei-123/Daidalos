#include "pose_mix.hpp"

#include "dai_anim.h"
#include "figure/rig.hpp"
#include "motion/joints.hpp"
#include "motion/names.hpp"

#include <string>

namespace daigame {
namespace {

daifigure::Skeleton skeleton_of(const dai_model *model) {
    daifigure::Skeleton s;
    const uint32_t nodes = dai_model_hierarchy_count(model);
    for (uint32_t i = 0; i < nodes; ++i) {
        const char *name = "";
        int32_t parent = -1;
        dai_model_hierarchy_node(model, i, &name, &parent);
        s.names.push_back(name ? name : "");
        s.parents.push_back(parent);
    }
    return s;
}

int spine_of(const daifigure::Skeleton &s) {
    return daimotion::map_names(s.names, s.parents).node_of[(size_t)daimotion::house_index("spine")];
}

std::vector<float> sample(dai_model *model, int clip, float seconds) {
    std::vector<float> trs((size_t)dai_model_hierarchy_count(model) * 10);
    dai_model_sample(model, clip, seconds, trs.data(), (uint32_t)(trs.size() / 10));
    return trs;
}

}  // namespace

bool has_upper_body(const dai_model *model) { return spine_of(skeleton_of(model)) >= 0; }

void mixed_sample(dai_model *model, int clip, float seconds, const ClipMix &mix, std::vector<float> *trs) {
    *trs = sample(model, clip, seconds);
    if (mix.from >= 0 && mix.weight < 1) {
        std::vector<float> blended = sample(model, mix.from, mix.from_seconds);
        static_assert(sizeof(dai_anim_trs) == 10 * sizeof(float), "a pose is ten floats per node");
        dai_anim_pose_blend(reinterpret_cast<dai_anim_trs *>(blended.data()),
                            reinterpret_cast<const dai_anim_trs *>(trs->data()), (uint32_t)(trs->size() / 10), mix.weight);
        trs->swap(blended);
    }
    if (mix.upper < 0) return;
    const daifigure::Skeleton skeleton = skeleton_of(model);
    const int spine = spine_of(skeleton);
    if (spine < 0) return;
    daifigure::Pose pose{ std::move(*trs) };
    daifigure::layer(skeleton, &pose, daifigure::Pose{ sample(model, mix.upper, mix.upper_seconds) }, spine);
    *trs = std::move(pose.trs);
}

}  // namespace daigame
