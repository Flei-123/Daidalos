// The move of a framed shot: the camera at a time, from its solved place. The
// written framing is met in the middle of the shot.
#ifndef DAI_FILM_DIRECTION_MOTION_HPP
#define DAI_FILM_DIRECTION_MOTION_HPP

#include "solver.hpp"

namespace daifilm {
namespace direction {

// `travelled`: how far the subject has gone since the camera was set up.
daigame::Camera camera_at(const Setup &setup, const Frame &frame, double local, double length, dai_vec3 travelled);

}  // namespace direction
}  // namespace daifilm

#endif
