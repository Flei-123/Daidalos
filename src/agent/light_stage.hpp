// The running game as the light baker sees it: every still piece with its
// colour, the lamps, the sun and the sky.
#ifndef DAI_AGENT_LIGHT_STAGE_HPP
#define DAI_AGENT_LIGHT_STAGE_HPP

#include "light/bake/bake.hpp"

namespace daiagent {

// Needs a session with a renderer that has drawn a picture: before the first
// one, materials and blockout shapes are not there yet.
dailight::BakeScene gather_bake_scene(const dailight::BakeSettings &settings);

}  // namespace daiagent

#endif
