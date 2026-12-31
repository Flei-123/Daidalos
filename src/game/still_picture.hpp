// The world behind a menu is drawn until it has come to rest, then shown again as a picture.
#ifndef DAI_GAME_STILL_PICTURE_HPP
#define DAI_GAME_STILL_PICTURE_HPP

#include "game.hpp"

#include "dai_render.h"

#include <cstdint>
#include <string>

namespace daigame {

// What the drawn world depends on while no tick passes. paused() of a behaviour may change any of it.
struct StillPicture {
    uint64_t document = 0;
    Camera camera;
    std::string effects, language;
    dai_postfx look{};
    int drawn = 0;              // whole frames since the last change
    bool shown = false;         // the last frame was the picture
};

// Draws `ui` over the picture and answers true, or false when the world has to be drawn.
bool draw_over_still(const Camera &camera);

}  // namespace daigame

#endif
