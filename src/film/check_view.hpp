// What the camera of one moment sees of the scene's boxes.
#ifndef DAI_FILM_CHECK_VIEW_HPP
#define DAI_FILM_CHECK_VIEW_HPP

#include "game.hpp"

#include <string>

namespace daifilm {

// Name of a node whose box the camera is in or which the near plane cuts, "" if none.
std::string camera_in(const daigame::Camera &camera);

// "the ground" or "the water" when the camera or a corner of its near plane is
// below their surface, "" if not.
std::string camera_under(const daigame::Camera &camera, float aspect);

enum class Framing { WHOLE, CUT_OFF, OUT, UNKNOWN };
// Whether the node's box is inside a picture of this shape.
Framing framing_of(const daigame::Camera &camera, float aspect, const std::string &node);

}  // namespace daifilm

#endif
