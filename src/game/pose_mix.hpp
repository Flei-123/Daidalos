// A skinned clip faded in over the one before it, with the upper body taken
// from a third. Used by the game (kit.clip) and the film (<node>.anim).
#pragma once

#include "dai_gltf.h"

#include <vector>

namespace daigame {

struct ClipMix {
    int   from = -1;            // clip being faded out, -1 = none
    float from_seconds = 0;
    float weight = 1;           // of the current clip over `from`
    int   upper = -1;           // clip the spine and above are taken from, -1 = none
    float upper_seconds = 0;
    bool  needed() const { return (from >= 0 && weight < 1) || upper >= 0; }
};

// Whether the model has a spine an upper body clip can be attached at.
bool has_upper_body(const dai_model *model);

// The local transforms of `clip` at `seconds` with `mix` applied (10 floats per node).
void mixed_sample(dai_model *model, int clip, float seconds, const ClipMix &mix, std::vector<float> *trs);

}  // namespace daigame
