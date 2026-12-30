#include "footfalls.hpp"

#include "../pose_mix.hpp"

#include <algorithm>

namespace daigame {
namespace {

// A contact starts once a foot is still, pictures after it has struck: up to this far
// above its lowest (m) the foot counts as down already.
const float TOUCH = 0.025f;

std::vector<float> ankle_heights(dai_model *model, int clip, int ankle, size_t frames) {
    const daifigure::Skeleton skeleton = skeleton_of(model);
    const float length = dai_model_animation_at(model, (uint32_t)clip).duration;
    std::vector<float> trs((size_t)dai_model_hierarchy_count(model) * 10), out;
    for (size_t i = 0; i < frames; ++i) {
        // the last frame of a loop would be sampled as its first
        const float seconds = std::min(length * i / (frames - 1), length * 0.999f);
        dai_model_sample(model, clip, seconds, trs.data(), (uint32_t)(trs.size() / 10));
        out.push_back(daifigure::placed(skeleton, daifigure::Pose{ trs }, ankle).position.y);
    }
    return out;
}

void begin_early(const std::vector<float> &heights, uint8_t bit, std::vector<uint8_t> *mask) {
    const float low = *std::min_element(heights.begin(), heights.end()) + TOUCH;
    const size_t frames = mask->size();
    // backwards and twice round, so that a contact at the start of a loop reaches its end
    for (size_t step = 2 * frames; step-- > 0;) {
        const size_t i = step % frames, after = (step + 1) % frames;
        if (((*mask)[after] & bit) && heights[i] <= low) (*mask)[i] |= bit;
    }
}

}  // namespace

std::vector<uint8_t> footfall_mask(dai_model *model, int clip) {
    float speed[2];
    const uint8_t *contacts = nullptr;
    uint32_t frames = 0;
    if (clip < 0 || !dai_model_animation_gait(model, (uint32_t)clip, speed, &contacts, &frames) || frames < 2) return {};
    std::vector<uint8_t> mask(contacts, contacts + frames);
    const daifigure::Skeleton skeleton = skeleton_of(model);
    for (int side = 0; side < 2; ++side) {
        const int ankle = skeleton.find(side ? "ankle_r" : "ankle_l");
        if (ankle >= 0) begin_early(ankle_heights(model, clip, ankle, frames), (uint8_t)(1 << side), &mask);
    }
    return mask;
}

}  // namespace daigame
