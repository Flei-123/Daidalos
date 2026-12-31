// What a viewer sees go wrong on a person: feet that slide, a walk on the spot, a head or
// a look that jumps. Measured on every picture of a shot, from the poses alone.
#ifndef DAI_FILM_CHECK_FIGURES_HPP
#define DAI_FILM_CHECK_FIGURES_HPP

#include "check_report.hpp"
#include "stage.hpp"

#include <string>

namespace daifilm {

// Where the foot joints were in every picture, for a measure of one's own.
bool judge_figures(const Film &film, const Shot &shot, Stage &stage, Report &report, std::vector<FootTrack> *feet,
                   std::string *error);

}  // namespace daifilm

#endif
