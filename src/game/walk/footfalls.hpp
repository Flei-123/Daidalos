// When the feet of a clip reach the ground, as a mask per frame: what a footstep is heard by.
#ifndef DAI_GAME_FOOTFALLS_HPP
#define DAI_GAME_FOOTFALLS_HPP

#include "dai_gltf.h"

#include <cstdint>
#include <vector>

namespace daigame {

// The clip's contacts (1 left, 2 right), each begun as early as its foot is down. Empty
// for a clip without contacts.
std::vector<uint8_t> footfall_mask(dai_model *model, int clip);

}  // namespace daigame

#endif
