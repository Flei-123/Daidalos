// What every clip of a model with legs does with its feet, measured once per model: recipe
// clips, library clips and foreign files alike.
#ifndef DAI_GAME_WALK_CLIP_GAIT_HPP
#define DAI_GAME_WALK_CLIP_GAIT_HPP

#include "legs.hpp"

#include <map>
#include <utility>

namespace daigame {

struct ClipGait {
    float speed[2] = { 0, 0 };          // x, z in model units per second, 0 = made to stand
    std::vector<uint8_t> contacts;      // bit n = leg n stands, evenly over the clip, empty without legs
    std::vector<ModelLeg> legs;
    std::vector<daifigure::SoleFloor> floors;   // per leg, for support_point()
};

using ClipGaits = std::map<std::pair<const dai_model *, int>, ClipGait>;

const ClipGait &clip_gait(dai_model *model, int clip);

}  // namespace daigame

#endif
