// How a title arrives and leaves, as a function of the time since its start.
#ifndef DAI_FILM_TITLE_MOTION_HPP
#define DAI_FILM_TITLE_MOTION_HPP

#include "title.hpp"

namespace daifilm {

struct WordMotion {
    float opacity = 1;
    float drop = 0;         // below its place, in font sizes
    float blur = 0;         // sigma in font sizes
};

// Word number `word` (from 0) at `local` seconds.
WordMotion word_motion(const Title &title, int word, double local);
// 0..1: the band behind the text, which comes and goes with the title.
float ground_level(const Title &title, double local);

// Seconds during which all `words` of the title stand still enough to be read.
double readable_seconds(const Title &title, int words);

}  // namespace daifilm

#endif
