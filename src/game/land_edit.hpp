// Digging into the terrain while the game runs. The file on disk stays; every
// run starts from it again.
#ifndef DAI_GAME_LAND_EDIT_HPP
#define DAI_GAME_LAND_EDIT_HPP

namespace daigame {

// A bowl with a low rim, in the physics, the picture and ground_height().
// false: no terrain there.
bool dig_crater(float x, float z, float radius, float depth);
void restore_dug_ground();

}  // namespace daigame

#endif
