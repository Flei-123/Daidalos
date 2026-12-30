// The walk of a four legged figure. The library holds biped motions only, so
// this one is computed from the figure's own legs.
#ifndef DAI_MOTION_QUADRUPED_WALK_HPP
#define DAI_MOTION_QUADRUPED_WALK_HPP

#include "retarget.hpp"

namespace daimotion {

/* True when the trunk lies instead of standing. */
bool is_four_legged(const Rig &figure);

bool quadruped_walk(const Rig &figure, Retargeted &out, std::string *err);

} // namespace daimotion

#endif
