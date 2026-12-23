// The photo studio the model and the texture stage share: an offscreen renderer
// under one fixed sun, outside any game.
#ifndef DAI_AGENT_STUDIO_HPP
#define DAI_AGENT_STUDIO_HPP

#include "dai_render.h"

#include <cstdint>
#include <string>
#include <vector>

namespace daiagent {

dai_renderer *open_studio(uint32_t width, uint32_t height, std::string *error);
void light_studio(dai_renderer *renderer, float shadow_extent);
// "quality=high occlusion=gtao", see docs/RENDERING.md.
bool set_studio_effects(dai_renderer *renderer, const std::string &text, std::string *error);
// The picture of the last frame as RGBA.
bool read_studio(dai_renderer *renderer, std::vector<uint8_t> &rgba);

}  // namespace daiagent

#endif
