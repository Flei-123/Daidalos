// How bright each lamp group of the baked light burns: what its lamps give now
// compared with what they gave in the bake. Power, flicker, scripts and switches
// all arrive here through the one list of lamps (docs/LIGHTING.md).
#include "game_state.hpp"

#include "dai_baked_light.h"

#include <algorithm>

namespace daigame {
namespace {

// A lamp that was off while baking may burn above the bake; not without end.
const float MOST = 4.0f;

float strength_of(const dai_light &l) { return l.intensity * std::max({ l.color.x, l.color.y, l.color.z }); }

// A group of glowing things alone follows the power of the grid part behind it.
float glow_level(const std::string &group) {
    const PowerRun &run = state().run.power;
    for (const std::vector<dai_node> *nodes : { &run.parts, &run.hangers })
        for (dai_node n : *nodes)
            if (light_group_of(n) == group) return power_level(n);
    return 1.0f;
}

}  // namespace

void dim_lamp_groups(const std::vector<dai_light> &lamps, const std::vector<dai_node> &owners) {
    const std::vector<dailight::LightGroup> &groups = state().baked.light.groups;
    if (groups.empty()) return;
    std::map<std::string, float> burning;
    for (size_t i = 0; i < lamps.size() && i < owners.size(); ++i)
        burning[light_group_of(owners[i])] += strength_of(lamps[i]);
    std::vector<float> factors;
    for (const dailight::LightGroup &g : groups)
        factors.push_back(g.power > 0 ? std::min(burning[g.name] / g.power, MOST) : glow_level(g.name));
    dai_render_light_groups(state().renderer, factors.data(), (uint32_t)factors.size());
}

}  // namespace daigame
