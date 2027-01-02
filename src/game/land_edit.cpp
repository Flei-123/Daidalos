#include "land_edit.hpp"

#include "decals/decals.hpp"
#include "destruction/rubble.hpp"
#include "game_state.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const float RIM_REACH = 1.6f;    // of the radius, where the thrown earth ends
const float RIM_HEIGHT = 0.3f;   // of the depth
const float CLODS_PER_METRE = 30; // of the radius, thrown out onto the rim

// Metres added to the ground at `d` radii from the middle, `around` radians. The rim is
// torn: higher here, lower there, so that it reads as thrown earth from far off.
float bowl(float d, float around, float depth) {
    const float torn = 1 + 0.3f * std::sin(5 * around) + 0.2f * std::sin(11 * around + 2);
    if (d < 1) return -depth * (1 - d * d) + depth * RIM_HEIGHT * torn * d * d * d * d;
    const float out = (RIM_REACH - d) / (RIM_REACH - 1);
    return depth * RIM_HEIGHT * torn * out * out;
}

// Dark thrown earth over hole and rim: height alone hardly reads from far off.
void stain(float x, float z, float radius, float depth, const std::string &material) {
    float y = 0;
    if (!state().run.land.ground.height_at(x, z, &y)) return;
    LaidDecal d;
    d.material = material;
    d.position = { x, y + depth * 0.5f, z };
    d.rotation = decal_rotation({ 0, 1, 0 }, 0);
    d.half_extent = { radius * 2, radius * 2, depth * 2 };   // deep enough for floor and rim
    lay_decal(d);
}

// Lumps of earth lying in and around the hole, and the dust of the dig.
void throw_earth(float x, float z, float radius) {
    float y = 0;
    if (!state().run.land.ground.height_at(x, z, &y)) return;
    Throw t;
    t.at = { x, y + radius * 0.2f, z };
    t.spread = { radius * 0.7f, 0.3f, radius * 0.7f };
    t.color = { 0.09f, 0.065f, 0.045f };
    t.count = (int)(radius * CLODS_PER_METRE);
    t.size = radius * 0.07f;
    t.out = radius;
    t.up = radius;
    throw_rubble(t);
    // above the bowl and thin: dust pooled inside it lights up as a white disc
    puff_dust(DAI_INVALID_NODE, { x, y + radius * 0.8f, z }, radius, 8, 0);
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

bool dig_crater(float x, float z, float radius, float depth, const std::string &soil) {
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
            const float aside = origin.x + ix * map.spacing - x, ahead = origin.z + iz * map.spacing - z;
            const float d = std::hypot(aside, ahead) / radius;
            if (d >= RIM_REACH) continue;
            map.values[(size_t)iz * map.samples + ix] += bowl(d, std::atan2(ahead, aside), depth);
            any = true;
        }
    if (!any) return false;
    g.run.land.dug = true;
    changed();
    throw_earth(x, z, radius);
    if (!soil.empty()) stain(x, z, radius, depth, soil);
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
