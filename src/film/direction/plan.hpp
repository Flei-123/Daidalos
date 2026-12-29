// From an idea in steps to a film file: varied shots, cuts on the beat, moves
// that suit the genre. Every line of the result can be changed by hand.
#ifndef DAI_FILM_DIRECTION_PLAN_HPP
#define DAI_FILM_DIRECTION_PLAN_HPP

#include <string>

namespace daifilm {
namespace direction {

// The brief (docs/FILM.md) as a .film text. false with "line N: reason".
bool plan_film(const std::string &brief, std::string *film, std::string *error);

}  // namespace direction
}  // namespace daifilm

#endif
