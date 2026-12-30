// Marked exceptions: <project>/settings/check_allow.json, one reason per entry.
#ifndef DAI_AGENT_CHECK_ALLOW_HPP
#define DAI_AGENT_CHECK_ALLOW_HPP

#include "world.hpp"

#include <string>

namespace daicheck {

// Drops the findings the list allows and returns how many. False with `error`
// when the list is broken or an entry has no reason.
bool apply_exceptions(const std::string &project, std::vector<Finding> *findings, int *allowed, std::string *error);

}  // namespace daicheck

#endif
