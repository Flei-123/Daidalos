// The brief film.plan reads.
#ifndef DAI_FILM_DIRECTION_PLAN_BRIEF_HPP
#define DAI_FILM_DIRECTION_PLAN_BRIEF_HPP

#include "plan_rules.hpp"

#include <string>
#include <vector>

namespace daifilm {
namespace direction {

struct Step {
    std::vector<std::string> subjects;
    float seconds = 4;
    std::string mood, partner, scene;
    bool important = false, moving = false;
    std::vector<std::string> says;
    int line = 0;
};

struct Brief {
    const Genre *genre = nullptr;
    std::vector<std::string> head;      // film lines taken over as they are
    float bpm = 0;
    int beats_per_bar = 4;
    std::vector<Step> steps;
};

bool read_brief(const std::string &text, Brief *out, std::string *error);

}  // namespace direction
}  // namespace daifilm

#endif
