// The hitbox beside a model: "<model>.glb.hit", one shape per line. Written by
// model.build / model.hitbox, read when a scene is made.
#ifndef DAI_GAME_HITBOX_FILE_HPP
#define DAI_GAME_HITBOX_FILE_HPP

#include "daidalos.h"

#include <string>
#include <vector>

namespace daigame {

const char *const HITBOX_SUFFIX = ".hit";

std::string hitbox_text(const std::vector<dai_compound_part> &parts);
std::vector<dai_compound_part> parse_hitbox(const std::string &text);
// The parts of an asset path (under assets/), empty when the model has none.
std::vector<dai_compound_part> asset_hitbox(const std::string &asset);
// The same as a dai_asset_hitbox_fn for the scene sync.
uint32_t resolve_hitbox(const char *asset, dai_compound_part *out, uint32_t max, void *user);

}  // namespace daigame

#endif
