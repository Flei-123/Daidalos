// The particle shaders a project brings: assets/shaders/<name>.glsl, compiled beside it
// to <name>.spv, which is what a packed game carries (docs/EFFECTS.md).
#ifndef DAI_GAME_EFFECT_SHADERS_HPP
#define DAI_GAME_EFFECT_SHADERS_HPP

#include <string>

namespace daigame {

// <folder of source>/<name>.spv from `source`, a file on disk; untouched when nothing
// changed. False with the compiler's words when it fails or is not installed.
bool compile_effect(const std::string &source, std::string *error);
bool effect_compiler_present();

// The particle blend of the shader `look` names, -1 when the project has none such.
int effect_blend(const std::string &look);
void forget_effects();      // the next use reads the files again

} // namespace daigame

#endif
