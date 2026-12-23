#ifndef DAI_GAME_SCRIPT_PARAMS_HPP
#define DAI_GAME_SCRIPT_PARAMS_HPP

#include <cstddef>
#include <string>

namespace daigame {

// "a=1,b=x" -> "var params = {...};", or "" when there is nothing to set.
std::string script_params_js(const char *code, size_t len, const std::string &inner);

}  // namespace daigame

#endif
