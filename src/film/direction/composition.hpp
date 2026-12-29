// The rules of a good picture, before any obstacle: how much of the subject is
// seen, where it sits and from which side.
#ifndef DAI_FILM_DIRECTION_COMPOSITION_HPP
#define DAI_FILM_DIRECTION_COMPOSITION_HPP

#include "spec.hpp"
#include "subject.hpp"

#include <vector>

namespace daifilm {
namespace direction {

struct Composition {
    dai_vec3 aim{};                 // the point the picture is built around
    float aim_y = 0;                // where it lands up the picture, -1 bottom .. 1 top
    float picture = 1;              // metres of the picture's height at the subject
    float yaw = 0;                  // heading from the aim to the camera, degrees
    float roll = 0;
    float camera_y = 0;             // height of the camera
    float elevation = 0;            // degrees above the aim; used instead of camera_y if not 0
};

Composition compose(const Frame &frame, const std::vector<Subject> &subjects, const Subject *partner, float aspect);

// The camera's side of the line between two, the same in every shot of them.
dai_vec3 line_side(const Subject &a, const Subject &b, bool other_side);

}  // namespace direction
}  // namespace daifilm

#endif
