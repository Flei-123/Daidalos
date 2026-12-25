// What film.check says about recordings.
#ifndef DAI_FILM_CHECK_VIDEO_HPP
#define DAI_FILM_CHECK_VIDEO_HPP

#include "check_report.hpp"
#include "screens.hpp"

namespace daifilm {

// Before any picture: files that cannot be read, and recordings that run out
// before their shot does. false when one cannot be read: nothing to render then.
bool judge_recordings(const Film &film, Screens &screens, Report &report);
// After the pictures: materials that never were there.
void judge_materials(const Film &film, const Screens &screens, Report &report);

}  // namespace daifilm

#endif
