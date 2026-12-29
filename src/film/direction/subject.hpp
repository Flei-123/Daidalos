// What a shot is about, measured in the loaded scene.
#ifndef DAI_FILM_DIRECTION_SUBJECT_HPP
#define DAI_FILM_DIRECTION_SUBJECT_HPP

#include "game.hpp"

#include <string>
#include <vector>

namespace daifilm {
namespace direction {

struct Subject {
    std::string name;               // as the shot names it
    dai_node node = 0;
    bool person = false;            // has a head joint
    bool joint = false;             // the shot names one joint of it
    dai_vec3 base{};                // middle of what it stands on
    dai_vec3 eyes{};                // the point to look at: eyes, joint, or middle of a thing
    float height = 1, width = 0.5f; // metres
    float head = 0.22f;             // metres from the head joint to the top, hat and all
    float facing = 0;               // heading in degrees it looks to
    std::vector<dai_vec3> points;   // spread over it, for sight lines; the eyes come first
};

// "Node" or "Node.joint". false with the reason in *error.
bool find_subject(const std::string &name, Subject *out, std::string *error);

}  // namespace direction
}  // namespace daifilm

#endif
