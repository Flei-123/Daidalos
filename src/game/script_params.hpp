#ifndef DAI_GAME_SCRIPT_PARAMS_HPP
#define DAI_GAME_SCRIPT_PARAMS_HPP

#include <cstddef>
#include <string>

namespace daigame {

// "a=1,b=x" -> "var params = {...};", or "" when there is nothing to set.
std::string script_params_js(const char *code, size_t len, const std::string &inner);

// The same values for the variables the behaviour declares as fields (`let speed = 5`), to
// be run after its file, which installs the defaults, and before init().
std::string script_fields_js(const char *code, size_t len, const std::string &inner);

}  // namespace daigame

#endif
