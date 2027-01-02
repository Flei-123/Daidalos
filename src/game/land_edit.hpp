// Digging into the terrain while the game runs. The file on disk stays; every
// run starts from it again.
#ifndef DAI_GAME_LAND_EDIT_HPP
#define DAI_GAME_LAND_EDIT_HPP

#include <string>

namespace daigame {

// A bowl with a torn rim; `soil` is a decal material for the thrown earth (empty: none), in the physics, the picture and ground_height().
// false: no terrain there.
bool dig_crater(float x, float z, float radius, float depth, const std::string &soil);
void restore_dug_ground();

}  // namespace daigame

#endif
