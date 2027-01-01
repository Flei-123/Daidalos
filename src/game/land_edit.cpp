#include "land_edit.hpp"

#include "game_state.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const float RIM_REACH = 1.6f;    // of the radius, where the thrown earth ends
const float RIM_HEIGHT = 0.22f;  // of the depth

// Metres added to the ground at `d` radii from the middle.
float bowl(float d, float depth) {
    if (d < 1) return -depth * (1 - d * d) + depth * RIM_HEIGHT * d * d * d * d;
    const float out = (RIM_REACH - d) / (RIM_REACH - 1);
    return depth * RIM_HEIGHT * out * out;
}

void changed() {
    GroundCache &ground = state().ground;
    ++ground.version;
    ground.repaint = true;
    dailand::Heights &map = ground.heights;
    const auto ends = std::minmax_element(map.values.begin(), map.values.end());
    map.lowest = *ends.first;
    map.highest = *ends.second;
}

}  // namespace

bool dig_crater(float x, float z, float radius, float depth) {
    State &g = state();
    if (!g.run.land.ground.map || radius <= 0 || depth <= 0) return false;
    dailand::Heights &map = g.ground.heights;
    const dai_vec3 origin = g.run.land.ground.origin();
    const int last = (int)map.samples - 1;
    const auto index = [&](float at, float from) {
        return std::clamp((int)std::lround((at - from) / map.spacing), 0, last);
    };
    const float reach = radius * RIM_REACH;
    const int x0 = index(x - reach, origin.x), x1 = index(x + reach, origin.x);
    const int z0 = index(z - reach, origin.z), z1 = index(z + reach, origin.z);
    if (g.ground.pristine.empty()) g.ground.pristine = map.values;
    bool any = false;
    for (int iz = z0; iz <= z1; ++iz)
        for (int ix = x0; ix <= x1; ++ix) {
            const float d = std::hypot(origin.x + ix * map.spacing - x, origin.z + iz * map.spacing - z) / radius;
            if (d >= RIM_REACH) continue;
            map.values[(size_t)iz * map.samples + ix] += bowl(d, depth);
            any = true;
        }
    if (!any) return false;
    g.run.land.dug = true;
    changed();
    return true;
}

void restore_dug_ground() {
    State &g = state();
    if (g.ground.pristine.empty() || g.run.land.dug) return;
    if (g.ground.pristine.size() == g.ground.heights.values.size()) g.ground.heights.values = g.ground.pristine;
    g.ground.pristine.clear();
    changed();
}

}  // namespace daigame
