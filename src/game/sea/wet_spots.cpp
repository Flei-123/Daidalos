#include "splash.hpp"

#include "../game_state.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const float SAME_SPOT = 2.2f;           // metres
const double DRY_AFTER = 45;            // seconds to a third
const float DRY = 0.03f;
const size_t REMEMBERED = 96;

float between(const dai_vec3 &a, const dai_vec3 &b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

}  // namespace

void wet_from(const Splash &s) {
    std::vector<dai_wet_spot> &spots = state().run.land.splashes.spots;
    // water climbs a wall, so the middle is above where it hit
    const dai_vec3 at{ s.at.x, s.at.y + 0.3f * s.power, s.at.z };
    const float radius = 0.8f + 0.5f * s.wide + 0.55f * s.power, wetness = std::min(1.0f, 0.35f + 0.2f * s.power);
    for (dai_wet_spot &old : spots) {
        if (between(old.at, at) > SAME_SPOT) continue;
        old.radius = std::max(old.radius, radius);
        old.wetness = std::max(old.wetness, wetness);
        return;
    }
    if (spots.size() < REMEMBERED) spots.push_back(dai_wet_spot{ at, radius, wetness });
}

void dry_spots(double dt) {
    std::vector<dai_wet_spot> &spots = state().run.land.splashes.spots;
    const float left = (float)std::exp(-dt / DRY_AFTER);
    for (dai_wet_spot &s : spots) s.wetness *= left;
    spots.erase(std::remove_if(spots.begin(), spots.end(), [](const dai_wet_spot &s) { return s.wetness < DRY; }), spots.end());
}

void show_wet_spots() {
    const State &g = state();
    const dai_vec3 eye = g.has_viewer ? g.viewer : game_camera().eye;
    std::vector<dai_wet_spot> spots = g.run.land.splashes.spots;
    const size_t shown = std::min(spots.size(), (size_t)DAI_WET_SPOTS);
    // the wettest of the near ones
    const auto counts = [&eye](const dai_wet_spot &s) { return s.wetness / (4 + between(s.at, eye)); };
    std::partial_sort(spots.begin(), spots.begin() + (long)shown, spots.end(),
                      [&counts](const dai_wet_spot &a, const dai_wet_spot &b) { return counts(a) > counts(b); });
    dai_render_wet_spots(g.renderer, spots.data(), (uint32_t)shown);
}

}  // namespace daigame
