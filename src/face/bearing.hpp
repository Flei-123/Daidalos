// Head, eyes and chest of a posed figure: where it looks and how it breathes. Works
// on the local transforms dai_model_sample() gives, whatever clip they came from.
#ifndef DAI_FACE_BEARING_HPP
#define DAI_FACE_BEARING_HPP

#include "dai_gltf.h"
#include "life.hpp"

#include <vector>

namespace daiface {

// Something the face looked at before; `ago` = seconds since the look left it.
struct PastGaze {
    bool     on = false;
    dai_vec3 at{};
    float    ago = 0;
};

struct Gaze {
    bool     on = false;
    dai_vec3 at{};              // in the space of the model
    float    attention = 1;     // 0..1: how much the head goes along with the eyes
    // Oldest first: a change of the look takes time, the eyes are there first.
    std::vector<PastGaze> before;
};

const float GAZE_MEMORY = 0.8f;     // s after which an earlier target no longer shows

// What the lids have to do so that they stay on the eyes, -1 down .. 1 up.
struct Bearing { float eyes_up = 0; };

// Where a joint is in the rest pose, in the space of the model. false = there is none.
bool joint_place(dai_model *model, const char *name, dai_vec3 *out);

// Turns the joints named in the house skeleton (docs/PEOPLE.md); a figure that lacks
// some keeps the rest. `life` 0..1 scales what life_at() said.
Bearing bear(const dai_model *model, const Gaze &gaze, const Life &life, float amount, std::vector<float> *trs);

}  // namespace daiface

#endif
