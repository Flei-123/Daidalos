// The film camera of one moment, from the cam.* values of a shot.
#ifndef DAI_FILM_RIG_HPP
#define DAI_FILM_RIG_HPP

#include "bindings.hpp"
#include "follow.hpp"
#include "game.hpp"

#include <string>
#include <vector>

namespace daifilm {

struct View {
    daigame::Camera camera;
    float focus = 0;                // metres that are sharp, 0 = no depth of field
    bool focus_named = false;       // the shot has a cam.focus
};

// What the shot does not say comes from `fallback` (the scene's own camera).
// `follow`: null unless the shot says cam.follow.
View film_view(const std::vector<Binding> &bindings, double time, const daigame::Camera &fallback,
               const NodePlace &place, const Follow *follow, float aspect);

// The word of a camera track at `time`, "" without one.
std::string camera_word(const std::vector<Binding> &bindings, const char *name, double time);

}  // namespace daifilm

#endif
