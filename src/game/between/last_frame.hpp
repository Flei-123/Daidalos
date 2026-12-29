// What the last frame drew, for motion blur: the renderer is told where everything was.
// Kept only while something is smeared, by a film or the effect motion_blur.
#ifndef DAI_GAME_LAST_FRAME_HPP
#define DAI_GAME_LAST_FRAME_HPP

#include "between/blend.hpp"

namespace daigame {

struct LastFrame {
    daibetween::Drawn drawn;
    double moment = 0;          // seconds of the game it showed
    float share = -1;           // what open_shutter() said
};

// Keeps the `count` things in State::instances as what the frame drew at that moment.
void remember_frame(uint32_t count, float alpha);
// Hands the renderer the joints and faces of the `count` things in State::instances and, if
// they are smeared, where all of them were. After apply_effects().
void show_motion(uint32_t count, float alpha);

}  // namespace daigame

#endif
