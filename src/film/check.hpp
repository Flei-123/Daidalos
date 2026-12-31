// The eyes of an agent that cannot watch its film: what looks wrong, when and
// in which shot.
#ifndef DAI_FILM_CHECK_HPP
#define DAI_FILM_CHECK_HPP

#include "film.hpp"

#include "dai_doc.h"

#include <string>
#include <vector>

namespace daifilm {

struct Finding {
    // "slide", "treadmill", "snap", "black", "burnt", "inside", "under", "subject", "flicker", "jerk", "beat", "sound", "video", "title",
    // and of direction/review.hpp: "small", "headroom", "hidden", "background", "soft", "flat", "speed",
    // "repeat", "axis", "exposure", "blocked", "moved"
    std::string kind;
    std::string shot, message;
    double from = 0, to = 0;    // film seconds
};

// One foot joint of one figure through a shot.
struct FootSample { double time; dai_vec3 node, joint; };
struct FootTrack {
    std::string shot, who, joint;
    std::vector<FootSample> samples;
};

// Looks at every `every`-th picture (0: three of each shot) in the running session's renderer, whose
// size may be smaller than the film's.
bool check_film(const Film &film, const std::string &project, int every, std::vector<Finding> *findings,
                std::vector<FootTrack> *feet,
                std::string *error);

}  // namespace daifilm

#endif
