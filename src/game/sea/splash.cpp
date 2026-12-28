#include "splash.hpp"

#include "sea.hpp"

#include "../game_state.hpp"
#include "../staging.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const uint32_t SEARCH_TICKS = 45;
const float LEAST_WAVES = 0.4f;         // metres; lower ones only lap
const float LEAST_POWER = 1.3f;         // metres per second
const float RISE_COUNTS = 0.45f;        // of the water's way up, against its way to the wall
const float SLAM = 1.5f;                // from below against a deck, all of it stops at once
const float CREST_ABOVE = 0.4f;         // metres of water that may stand above a deck and still break on it
const float LOUD_POWER = 2.2f;          // metres per second
const double SOUND_GAP = 0.35;          // seconds
const double REST = 0.9;                // seconds until the same wall is hit again

dai_vec3 eye() {
    const State &g = state();
    return g.has_viewer ? g.viewer : game_camera().eye;
}

// Where the site is now: its node may be a boat.
bool place_of(const SplashSite &s, dai_vec3 *at, dai_vec3 *out) {
    NodeBox box;
    if (!node_box(s.node, &box)) return false;
    const dai_vec3 way = rotate(box.rotation, s.local);
    *at = dai_vec3{ box.centre.x + way.x, box.centre.y + way.y, box.centre.z + way.z };
    *out = rotate(box.rotation, s.out);
    return true;
}

// How hard the water comes, in metres per second; 0 when it does not reach the wall.
float power_at(const SplashSite &s, const WaterPoint &w, dai_vec3 at, dai_vec3 out, double dt) {
    const float bottom = at.y - s.half_height, top = at.y + s.half_height;
    if (w.y < bottom || w.y > top + CREST_ABOVE) return 0;
    if (s.level < bottom) return std::max(0.0f, w.rise) * SLAM;
    const float push = -(float)(((w.drift_x - s.drift_x) * out.x + (w.drift_z - s.drift_z) * out.z) / dt);
    return push <= 0 ? 0 : push + std::max(0.0f, w.rise) * RISE_COUNTS;
}

// Bank event "splash"; one at a time stands for all the walls hit in that moment.
void sound_splash(const Splash &splash, uint32_t seed) {
    SplashRun &run = state().run.land.splashes;
    const double now = land_seconds(0);
    if (splash.power < LOUD_POWER || now < run.silent_until) return;
    run.silent_until = now + SOUND_GAP;
    const float volume = std::min(1.0f, splash.power / 6);
    sound_at(Heard{ run_tick(), "splash", volume, 0.85f + 0.3f * chance(seed, 51), splash.at });
}

void begin_splash(const Splash &splash) {
    SplashRun &run = state().run.land.splashes;
    wet_from(splash);
    throw_drops(splash, ++run.bursts);
    sound_splash(splash, run.bursts);
}

void watch(SplashSite *s, double dt) {
    dai_vec3 at{}, out{};
    WaterPoint w;
    if (!place_of(*s, &at, &out) || !water_at(at.x, at.z, &w)) return;
    const double now = land_seconds(0);
    const float power = s->begun && now >= s->rests_until ? power_at(*s, w, at, out, dt) : 0;
    s->begun = true;
    s->level = w.y;
    s->drift_x = w.drift_x;
    s->drift_z = w.drift_z;
    if (power < LEAST_POWER) return;
    const uint32_t seed = state().run.land.splashes.bursts;
    s->rests_until = now + REST * (0.7 + 0.9 * chance(seed, 50));       // or a whole wall splashes in step
    begin_splash(Splash{ dai_vec3{ at.x, w.y, at.z }, out, s->wide, power });
}

}  // namespace

void update_splashes(double dt) {
    SplashRun &run = state().run.land.splashes;
    const float waves = sea_height();
    dry_spots(dt);
    if (waves < LEAST_WAVES || dt <= 0) {
        run.sites.clear();
        return;
    }
    dai_vec3 level{};
    live_transform(state().run.land.water, &level, nullptr);
    if (run.ticks++ % SEARCH_TICKS == 0) run.sites = find_splash_sites(eye(), level.y, waves);
    for (SplashSite &s : run.sites) watch(&s, dt);
    throw_spindrift(eye(), level.y, run.ticks);
}

}  // namespace daigame
