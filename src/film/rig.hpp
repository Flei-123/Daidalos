// The film camera of one moment, from the cam.* values of a shot.
#ifndef DAI_FILM_RIG_HPP
#define DAI_FILM_RIG_HPP

#include "bindings.hpp"
#include "game.hpp"

#include <string>
#include <vector>

namespace daifilm {

struct View {
    daigame::Camera camera;
    float focus = 0;                // metres that are sharp, 0 = no depth of field
};

// What the shot does not say comes from `fallback` (the scene's own camera).
View film_view(const std::vector<Binding> &bindings, double time, const daigame::Camera &fallback,
               const NodePlace &place);

}  // namespace daifilm

#endif
