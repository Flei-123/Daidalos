// From one camera to another without a jump: the way between a sequence and the
// player's own eyes.
#ifndef DAI_FILM_HANDOVER_HPP
#define DAI_FILM_HANDOVER_HPP

#include "game.hpp"

namespace daifilm {

// weight 0 = `from`, 1 = exactly `to`; eased, so it neither starts nor stops with a jerk.
daigame::Camera hand_over(const daigame::Camera &from, const daigame::Camera &to, double weight);

}  // namespace daifilm

#endif
