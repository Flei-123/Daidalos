// Shared by the files of src/hud/.
#ifndef DAI_HUD_INTERNAL_HPP
#define DAI_HUD_INTERNAL_HPP

#include "dai_hud.h"

#include <string>

namespace daihud {

// {name} replaced by what the host of dai_hud_vars says about node `n`.
std::string expand_vars(dai_node n, const char *text);

}  // namespace daihud

#endif
