// A skinned clip taking over from the one before it, with the upper body taken
// from a third. Used by the game (kit.clip) and the film (<node>.anim).
#pragma once

#include "dai_gltf.h"
#include "figure/rig.hpp"

#include <vector>

namespace daigame {

struct ClipMix {
    int   from = -1;            // clip switched away from, -1 = none
    float from_at = 0;          // where it was at the switch
    float to_at = 0;            // where the new one started
    float since = 0;            // seconds since the switch
    float length = 0;           // seconds until nothing is left of the old pose
    int   upper = -1;           // clip the spine and above are taken from, -1 = none
    float upper_seconds = 0;
    bool  needed() const { return (from >= 0 && since < length) || upper >= 0; }
};

daifigure::Skeleton skeleton_of(const dai_model *model);
// The joint a body leans and layers at, -1 = none.
int spine_of(const daifigure::Skeleton &skeleton);

// Whether the model has a spine an upper body clip can be attached at.
bool has_upper_body(const dai_model *model);

// The local transforms of `clip` at `seconds` with `mix` applied (10 floats per node).
void mixed_sample(dai_model *model, int clip, float seconds, const ClipMix &mix, std::vector<float> *trs);

}  // namespace daigame
