// Turns the running scene into what the rules look at: what is seen, where one
// bumps, and the ground one walks on.
#ifndef DAI_AGENT_CHECK_GATHER_HPP
#define DAI_AGENT_CHECK_GATHER_HPP

#include "world.hpp"

#include <string>

namespace daicheck {

void gather_world(const std::string &project, World *out);

}  // namespace daicheck

#endif
