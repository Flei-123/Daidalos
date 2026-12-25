// Which picture of which recording a moment of the film shows. It depends on
// the film's time alone, so a jump shows what playing shows.
#ifndef DAI_FILM_VIDEO_TIME_HPP
#define DAI_FILM_VIDEO_TIME_HPP

#include "film.hpp"

#include <vector>

namespace daifilm {

// The recordings of `shot`: its own, and the film's for materials it names none.
std::vector<const Video *> videos_of(const Film &film, const Shot &shot);

// The picture of the recording at film time `time`, counted at `rate` from its
// start and not yet held or looped.
long video_step(const Video &video, double time, double rate);

// The same as an index into the `count` pictures there are.
long video_picture(const Video &video, double time, long count, double rate);

}  // namespace daifilm

#endif
