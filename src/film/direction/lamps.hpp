// The set lamps of one shot, placed around its subject as seen from its camera.
// They live in the loaded scene only, so the next take is without them.
#ifndef DAI_FILM_DIRECTION_LAMPS_HPP
#define DAI_FILM_DIRECTION_LAMPS_HPP

#include "sight.hpp"
#include "spec.hpp"
#include "subject.hpp"

#include <vector>

namespace daifilm {
namespace direction {

struct Lamp {
    dai_vec3 at{}, towards{};
    float intensity = 1, width = 1, height = 1;
    float color[3] = { 1, 1, 1 };
};

// `camera`: where the shot looks from.
void plan_lamps(const LightSpec &spec, const Subject &subject, dai_vec3 camera, const Obstacles &obstacles,
                std::vector<Lamp> *out);

// Into the loaded scene; the nodes in the order of `lamps`.
std::vector<dai_node> set_lamps(const std::vector<Lamp> &lamps);

}  // namespace direction
}  // namespace daifilm

#endif
