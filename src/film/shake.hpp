// The hand holding the camera: the same jolt at the same time.
#ifndef DAI_FILM_SHAKE_HPP
#define DAI_FILM_SHAKE_HPP

#include "game.hpp"

#include <cstdint>

namespace daifilm {

void shake_camera(daigame::Camera *camera, double time, float metres, float rate, uint32_t seed);

}  // namespace daifilm

#endif
