// One picture per finding, taken with the game's own renderer.
#ifndef DAI_AGENT_CHECK_PICTURES_HPP
#define DAI_AGENT_CHECK_PICTURES_HPP

#include "world.hpp"

#include <string>

namespace daicheck {

// Fills Finding::picture for the first `most` findings; `folder` must exist.
bool photograph(const World &world, std::vector<Finding> *findings, const std::string &folder, int most,
                std::string *error);

}  // namespace daicheck

#endif
