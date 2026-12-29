// Names an agent may get wrong: every unknown one is answered with the closest known.
#ifndef DAI_HUMAN_NAMES_HPP
#define DAI_HUMAN_NAMES_HPP

#include <string>
#include <vector>

namespace daihuman {

/* "unknown face slider 'nose_with', did you mean 'nose_width'? Known: ..." */
std::string unknown_name(const std::string &what, const std::string &name, const std::vector<std::string> &known);

} // namespace daihuman

#endif
