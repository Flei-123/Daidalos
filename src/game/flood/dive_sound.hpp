#ifndef DAI_GAME_DIVE_SOUND_HPP
#define DAI_GAME_DIVE_SOUND_HPP

namespace daigame {

void update_dive_sound();       // once per tick, after the scripts have moved the camera
void release_dive_sound();      // before a run is thrown away

}  // namespace daigame

#endif
