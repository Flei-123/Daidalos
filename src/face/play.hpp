// A face as somebody orders it, on a figure in the pose of its clip.
#ifndef DAI_FACE_PLAY_HPP
#define DAI_FACE_PLAY_HPP

#include "bearing.hpp"
#include "expressions.hpp"

namespace daiface {

struct Order {
    Channels    channels{};
    std::string expression;
    float       amount = 1, life = 1;
    uint32_t    seed = 0;
    Gaze        gaze;
};

struct Played {
    std::vector<float> trs;         // for dai_model_pose_local()
    std::vector<float> weights;     // for dai_render_faces(), one per shape of the model
};

inline bool has_face(const dai_model *model) { return dai_model_shape_count(model) > 0; }

// `seconds` into the clip (-1 = none), `moment` on the clock that life goes by.
Played play(dai_model *model, int clip, float seconds, const Order &order, double moment);
// The weights alone, on a pose that is there already: head, eyes and chest of `trs` are turned.
std::vector<float> play_on(dai_model *model, int clip, float seconds, const Order &order, double moment,
                           std::vector<float> *trs);

}  // namespace daiface

#endif
