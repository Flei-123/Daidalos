// How far the voices of a film stand out from what plays beside them.
#ifndef DAI_FILM_VOICE_LEVEL_HPP
#define DAI_FILM_VOICE_LEVEL_HPP

#include "film.hpp"

#include <cstdint>
#include <vector>

namespace daifilm {

// Of every Film::speeches, in dB over everything else while it speaks, in the band words
// live from; ALONE where nothing else sounds or the line has no recording.
const double ALONE = 99;
std::vector<double> stand_out(const Film &film, const std::vector<float> &voices, const std::vector<float> &all,
                              uint32_t rate);

}  // namespace daifilm

#endif
