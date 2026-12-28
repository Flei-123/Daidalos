// From a tree of plain data to styled boxes.
#ifndef DAI_UIKIT_BUILD_HPP
#define DAI_UIKIT_BUILD_HPP

#include "box.hpp"

#include <functional>

namespace daiui {

struct BuildContext {
    const Sheet &sheet;
    const Host &host;
    const Settings &settings;
    std::function<unsigned(const std::string &id)> states;      // hover, focus, active of last time
};

// False with the reason: an unknown element or property, a control without an id, an id used twice.
bool build_tree(const BuildContext &context, const Node &root, Tree *out, std::string *error);

}  // namespace daiui

#endif
