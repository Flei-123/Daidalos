// The eyelids of a film's blink= cuts, as a function of the film time alone.
#ifndef DAI_FILM_BLINK_HPP
#define DAI_FILM_BLINK_HPP

#include "film.hpp"

namespace daifilm {

// 0 = eyes open, 1 = shut.
float lids_at(const Film &film, double time);

}  // namespace daifilm

#endif
