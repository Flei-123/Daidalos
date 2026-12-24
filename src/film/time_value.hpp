// Times as a film file writes them: "2", "2.5s", "3beat", "2bar+1beat",
// "50%" and "end-0.5" (the last two relative to the block's length).
#ifndef DAI_FILM_TIME_VALUE_HPP
#define DAI_FILM_TIME_VALUE_HPP

#include <string>

namespace daifilm {

struct Clock {
    double bpm = 0;
    int beats_per_bar = 4;
    double length = -1;     // of the block; below zero: "%" and "end" are not known
};

// false with a reason when the text is not a time.
bool parse_time(const std::string &text, const Clock &clock, double *seconds, std::string *why);

}  // namespace daifilm

#endif
