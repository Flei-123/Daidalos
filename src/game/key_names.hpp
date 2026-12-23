// The names behaviours use in input.key(), shared with the agent tool so that a
// scripted "w" means the same key a player presses.
#ifndef DAI_GAME_KEY_NAMES_HPP
#define DAI_GAME_KEY_NAMES_HPP

#include <cstdint>

namespace daigame {

// Writes the key codes a name stands for (two for shift/ctrl/alt, one
// otherwise) and returns how many; 0 means the name is unknown.
int key_codes(const char *name, uint32_t out[2]);

}  // namespace daigame

#endif
