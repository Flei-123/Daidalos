// A person in a project is written into its licence list, like every downloaded asset.
#ifndef DAI_HUMAN_CREDITS_HPP
#define DAI_HUMAN_CREDITS_HPP

#include <string>
#include <vector>

namespace daihuman {

/* `archives` by name, for a model written to `model`. Outside a project's assets/ there
 * is no list, and nothing happens. */
bool credit(const std::vector<std::string> &archives, const std::string &model, std::string *err);

} // namespace daihuman

#endif
