// What a lens in millimetres means, the same for every way to set a film camera.
#ifndef DAI_FILM_LENS_HPP
#define DAI_FILM_LENS_HPP

#include "dai_effects.h"

#include <cmath>

namespace daifilm {

const float SENSOR_HEIGHT_MM = DAI_SENSOR_HEIGHT * 1000;

// The upright angle of view, degrees.
inline float fov_of_lens(float millimetres) {
    return 2 * std::atan(SENSOR_HEIGHT_MM / 2 / millimetres) * 180 / 3.14159265f;
}

}  // namespace daifilm

#endif
