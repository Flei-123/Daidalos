// What film.check says about titles: outside the picture, on top of each other,
// or gone before they are read. Needs fonts, no renderer.
#ifndef DAI_FILM_CHECK_TITLES_HPP
#define DAI_FILM_CHECK_TITLES_HPP

#include "check_report.hpp"
#include "film.hpp"

#include <string>

namespace daifilm {

// false with a reason when a font cannot be loaded.
bool judge_titles(const Film &film, const std::string &project, Report &report, std::string *error);

}  // namespace daifilm

#endif
