#include "play.hpp"

#include <algorithm>
#include <cmath>

namespace daiface {
namespace {

const float LID_FOLLOWS = 0.7f;     // the lids go most of the way with the eyes

void blink(float closed, Channels *c) {
    for (const auto &eye : { std::make_pair(DAI_FACE_eyeBlinkLeft, DAI_FACE_eyeWideLeft), std::make_pair(DAI_FACE_eyeBlinkRight, DAI_FACE_eyeWideRight) }) {
        float &lid = (*c)[eye.first], &wide = (*c)[eye.second];
        lid = std::max(lid, closed);
        wide *= 1 - closed;
    }
}

void follow_eyes(float up, Channels *c) {
    const float by = std::min(std::fabs(up), 1.0f) * LID_FOLLOWS;
    for (int channel : { up > 0 ? DAI_FACE_eyeLookUpLeft : DAI_FACE_eyeLookDownLeft, up > 0 ? DAI_FACE_eyeLookUpRight : DAI_FACE_eyeLookDownRight })
        (*c)[(size_t)channel] += by;
}

void add_to(const dai_model *model, const Channels &channels, std::vector<float> *weights) {
    for (uint32_t i = 0; i < weights->size(); ++i) {
        const int channel = channel_named(dai_model_shape_name(model, i));
        float &w = (*weights)[i];
        if (channel >= 0) w += channels[(size_t)channel];
        w = std::min(std::max(w, 0.0f), 1.0f);
    }
}

}  // namespace

std::vector<float> play_on(dai_model *model, int clip, float seconds, const Order &order, double moment,
                           std::vector<float> *trs) {
    const Life life = life_at(order.seed, moment);
    const Bearing bearing = bear(model, order.gaze, life, order.life, trs);
    std::vector<float> weights(dai_model_shape_count(model));
    dai_model_face(model, clip, seconds, weights.data(), (uint32_t)weights.size());
    Channels channels = order.channels;
    if (!order.expression.empty()) add_expression(order.expression, order.amount, &channels);
    blink(life.blink * order.life, &channels);
    follow_eyes(bearing.eyes_up, &channels);
    add_to(model, channels, &weights);
    return weights;
}

Played play(dai_model *model, int clip, float seconds, const Order &order, double moment) {
    Played out;
    out.trs.resize((size_t)dai_model_hierarchy_count(model) * 10);
    dai_model_sample(model, clip, seconds, out.trs.data(), (uint32_t)(out.trs.size() / 10));
    out.weights = play_on(model, clip, seconds, order, moment, &out.trs);
    return out;
}

}  // namespace daiface
