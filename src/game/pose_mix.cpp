#include "pose_mix.hpp"

#include "figure/inertial.hpp"
#include "motion/joints.hpp"
#include "motion/names.hpp"

#include <string>

namespace daigame {
namespace {

const float STEP = 1.0f / 60.0f;       // for the speed of the two clips at a switch

std::vector<float> sample(dai_model *model, int clip, float seconds) {
    std::vector<float> trs((size_t)dai_model_hierarchy_count(model) * 10);
    dai_model_sample(model, clip, seconds, trs.data(), (uint32_t)(trs.size() / 10));
    return trs;
}

// Before its start a clip would wrap to its end: there it counts as standing.
float step_before(float seconds) { return seconds >= STEP ? seconds - STEP : seconds; }

void carry_over(dai_model *model, int clip, const ClipMix &mix, std::vector<float> *trs) {
    const daifigure::Switch at{ { sample(model, mix.from, mix.from_at) }, { sample(model, mix.from, step_before(mix.from_at)) },
                                { sample(model, clip, mix.to_at) }, { sample(model, clip, step_before(mix.to_at)) }, STEP };
    daifigure::Pose pose{ std::move(*trs) };
    daifigure::inertialize(at, mix.since, mix.length, &pose);
    *trs = std::move(pose.trs);
}

}  // namespace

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

bool has_upper_body(const dai_model *model) { return spine_of(skeleton_of(model)) >= 0; }

void mixed_sample(dai_model *model, int clip, float seconds, const ClipMix &mix, std::vector<float> *trs) {
    *trs = sample(model, clip, seconds);
    if (mix.from >= 0 && mix.since < mix.length) carry_over(model, clip, mix, trs);
    if (mix.upper < 0) return;
    const daifigure::Skeleton skeleton = skeleton_of(model);
    const int spine = spine_of(skeleton);
    if (spine < 0) return;
    daifigure::Pose pose{ std::move(*trs) };
    daifigure::layer(skeleton, &pose, daifigure::Pose{ sample(model, mix.upper, mix.upper_seconds) }, spine);
    *trs = std::move(pose.trs);
}

}  // namespace daigame
