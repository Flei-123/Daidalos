#include "clip_gait.hpp"

#include "../game_state.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const float FRAMES_PER_SECOND = 30;

// The travel a clip declares about itself (motion/clip_extras.hpp); contacts beside a
// zero speed mean it was measured and stands.
bool declared_travel(const dai_model *model, int clip, float speed[2]) {
    const uint8_t *contacts = nullptr;
    uint32_t frames = 0;
    if (!dai_model_animation_gait(model, (uint32_t)clip, speed, &contacts, &frames)) return false;
    return frames > 0 || speed[0] != 0 || speed[1] != 0;
}

std::vector<daifigure::LegSamples> sample_legs(dai_model *model, int clip, const std::vector<ModelLeg> &legs,
                                               size_t frames, float length) {
    const daifigure::Skeleton skeleton = skeleton_of(model);
    std::vector<daifigure::LegSamples> out(legs.size());
    for (size_t l = 0; l < legs.size(); ++l) out[l] = { {}, legs[l].length, legs[l].rest_height };
    daifigure::Pose pose{ std::vector<float>(skeleton.names.size() * 10) };
    for (size_t i = 0; i < frames; ++i) {
        dai_model_sample(model, clip, length * i / frames, pose.trs.data(), (uint32_t)skeleton.names.size());
        for (size_t l = 0; l < legs.size(); ++l) out[l].frames.push_back(sole_points(skeleton, pose, legs[l]));
    }
    return out;
}

ClipGait measured(dai_model *model, int clip) {
    ClipGait out;
    float known[2];
    const bool declared = declared_travel(model, clip, known);
    if (declared) { out.speed[0] = known[0]; out.speed[1] = known[1]; }
    out.legs = model_legs(model);
    const float length = dai_model_animation_at(model, (uint32_t)clip).duration;
    if (out.legs.empty() || length <= 0) return out;
    const size_t frames = std::max<size_t>(2, (size_t)std::lround(length * FRAMES_PER_SECOND));
    const std::vector<daifigure::LegSamples> samples = sample_legs(model, clip, out.legs, frames, length);
    const daifigure::GaitMeasure gait = daifigure::measure_gait(samples, length / frames, declared ? known : nullptr);
    out.speed[0] = gait.speed[0];
    out.speed[1] = gait.speed[1];
    out.contacts = gait.contacts;
    out.contacts.push_back(out.contacts.front());       // the last picture of a loop is its first
    for (const daifigure::LegSamples &leg : samples) out.floors.push_back(daifigure::sole_floor(leg));
    return out;
}

}  // namespace

const ClipGait &clip_gait(dai_model *model, int clip) {
    static const ClipGait NONE;
    if (!model || clip < 0 || clip >= (int)dai_model_animation_count(model)) return NONE;
    const auto key = std::make_pair((const dai_model *)model, clip);
    auto found = state().gaits.find(key);
    if (found == state().gaits.end()) found = state().gaits.emplace(key, measured(model, clip)).first;
    return found->second;
}

}  // namespace daigame
