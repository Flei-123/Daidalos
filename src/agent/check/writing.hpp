// Finds writing in a model by its shape: several paper thin bodies in one plane
// (the letters) with a sheet or a wall right behind them.
#ifndef DAI_AGENT_CHECK_WRITING_HPP
#define DAI_AGENT_CHECK_WRITING_HPP

#include "world.hpp"

namespace daicheck {

// `solids` in model space; the result too.
std::vector<Writing> find_writing(const std::vector<std::unique_ptr<Solid>> &solids);

}  // namespace daicheck

#endif
