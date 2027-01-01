// How a person stands when a recipe brings no pose of its own: weight on one leg,
// nothing mirrored, a little breathing. Every seed stands differently.
#ifndef DAI_HUMAN_POSTURE_HPP
#define DAI_HUMAN_POSTURE_HPP

#include "figure.hpp"

#include <string>

namespace daihuman {

// Adds the clip "stand" unless the recipe brought its own under that name.
// `floor` is the ground height read_clips wants.
bool add_standing(const Figure &figure, double floor, daimodel::Recipe &out, std::string *err);

} // namespace daihuman

#endif
