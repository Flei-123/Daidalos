// Where the camera of a framed shot stands: subject size and place in the
// picture are met, the subject is seen and the camera is not stuck in anything.
#ifndef DAI_FILM_DIRECTION_SOLVER_HPP
#define DAI_FILM_DIRECTION_SOLVER_HPP

#include "sight.hpp"
#include "spec.hpp"
#include "subject.hpp"

#include <string>
#include <vector>

namespace daifilm {
namespace direction {

struct Setup {
    dai_vec3 eye{}, look{};
    dai_vec3 aim{};                 // the point of the subject the composition is built on
    float lens = 50;                // mm
    float roll = 0;
    float distance = 1;             // camera to aim
    float picture = 1;              // metres of the picture's height at the subject
    float aspect = 1.778f;
    float gaze = 0;                 // -1 the subject looks to the left of the picture, 1 to the right
    float at = 0.5f;                // where the aim lands across the picture
    float reveal = 0;               // metres the camera starts to the side of its place
    // what had to give: empty when the shot stands as written
    std::string moved, blocked;
};

// `partner`: the over= or toward= subject, null without one.
Setup solve_frame(const Frame &frame, const std::vector<Subject> &subjects, const Subject *partner, float aspect,
            const Obstacles &obstacles);

}  // namespace direction
}  // namespace daifilm

#endif
