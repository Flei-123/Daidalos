#include "storm.hpp"

#include "sea.hpp"

#include "../game_state.hpp"
#include "../staging.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const float CALM_WIND = 0.08f;          // share of the wind that blows at strength 0
const float GUSTS = 0.28f;              // of the wind, up and down
const double SOAKING = 14, DRYING = 150;        // seconds to a third
const float RAIN_BEGINS = 0.18f, RAIN_FULL = 0.85f;
const float LIGHTNING_BEGINS = 0.4f;
const double KEPT_STRIKES = 25;         // seconds; thunder from farther away is not heard
const double RAIN_BOX = 16;             // metres in which the renderer repeats the rain

float smooth(float from, float to, float v) {
    const float t = std::min(1.0f, std::max(0.0f, (v - from) / (to - from)));
    return t * t * (3 - 2 * t);
}

// Around 0, never quite the same: three swings that do not add up to a rhythm.
float gust(double seconds) {
    return (float)(0.5 * std::sin(seconds * 0.83) + 0.3 * std::sin(seconds * 2.17 + 1.3) + 0.2 * std::sin(seconds * 5.3 + 4.1));
}

bool storm_node(dai_node_desc *r) { return land_record(state().run.land.storm, r) && r->storm; }

// Where the ramp is at this tick. Its end is written into the node, so what a script or
// the scene says next counts again.
float follow_ramp(StormRamp *ramp, dai_node node) {
    const float share = std::min(1.0f, (float)(run_tick() - ramp->begins) / (float)ramp->ticks);
    if (share >= 1) {
        const float value[3] = { ramp->to, 0, 0 };
        write_property(node, "storm.strength", value);
        ramp->on = false;
        return ramp->to;
    }
    return ramp->from + (ramp->to - ramp->from) * share * share * (3 - 2 * share);
}

void soak(StormRun *s, float rain, double dt) {
    if (s->soaked < 0) s->soaked = rain;        // it has been raining before the scene began
    const double pace = rain > s->soaked ? SOAKING : DRYING;
    s->soaked += (rain - s->soaked) * (float)(1 - std::exp(-dt / pace));
}

bool same_place(dai_vec3 a, dai_vec3 b) { return a.x == b.x && a.z == b.z; }

// `storm.strike` is how a film calls lightning. It strikes once the place stands still:
// a track that glides from one place to the next strikes on arrival, not all the way.
void strike_as_told(const dai_node_desc &r) {
    StormRun &s = state().run.land.weather;
    if (same_place(r.storm_strike, s.told) && !same_place(r.storm_strike, s.struck)) {
        s.struck = r.storm_strike;
        strike_lightning(r.storm_strike.x, r.storm_strike.z);
    }
    s.told = r.storm_strike;
}

void follow_lightning(const dai_node_desc &r, double from, double to) {
    StormRun &s = state().run.land.weather;
    dai_vec3 middle{};
    live_transform(state().run.land.storm, &middle, nullptr);
    Strike strike;
    const float often = r.storm_lightning * smooth(LIGHTNING_BEGINS, 1, s.strength);
    if (strike_between(from, to, often, (uint32_t)r.storm_seed, middle, &strike)) s.strikes.push_back(strike);
    sound_thunder(&s.strikes, to);
    s.strikes.erase(std::remove_if(s.strikes.begin(), s.strikes.end(),
                                   [to](const Strike &k) { return to - k.seconds > KEPT_STRIKES; }), s.strikes.end());
}

}  // namespace

void update_storm(double dt) {
    StormRun &s = state().run.land.weather;
    dai_node_desc r{};
    s.active = storm_node(&r);
    if (!s.active) {
        s = StormRun();
        return;
    }
    const double now = land_seconds(0);
    s.strength = s.ramp.on ? follow_ramp(&s.ramp, state().run.land.storm) : r.storm_strength;
    s.strength = std::min(1.0f, std::max(0.0f, s.strength));
    const float blows = (CALM_WIND + (1 - CALM_WIND) * s.strength) * (1 + GUSTS * gust(now));
    s.wind = dai_vec3{ r.storm_wind.x * blows, 0, r.storm_wind.z * blows };
    s.rain_x = std::fmod(s.rain_x + s.wind.x * dt, RAIN_BOX);
    s.rain_z = std::fmod(s.rain_z + s.wind.z * dt, RAIN_BOX);
    soak(&s, storm_rain(r), dt);
    strike_as_told(r);
    follow_lightning(r, now - dt, now);
}

float storm_strength() { return state().run.land.weather.strength; }
dai_vec3 storm_wind() { return state().run.land.weather.wind; }
float storm_rain(const dai_node_desc &r) { return r.storm_rain * smooth(RAIN_BEGINS, RAIN_FULL, storm_strength()); }

float storm_spray() {
    dai_node_desc r{};
    return storm_node(&r) ? r.storm_spray : 1;
}

bool blend_storm(float to, double seconds) {
    StormRun &s = state().run.land.weather;
    dai_node_desc r{};
    if (!storm_node(&r)) return false;
    const float from = s.ramp.on || s.active ? s.strength : r.storm_strength;
    const uint64_t ticks = (uint64_t)std::max(1.0, std::ceil(seconds / tick_seconds()));
    s.ramp = StormRamp{ true, from, std::min(1.0f, std::max(0.0f, to)), run_tick(), ticks };
    return true;
}

bool strike_lightning(float x, float z) {
    StormRun &s = state().run.land.weather;
    dai_node_desc r{};
    if (!storm_node(&r)) return false;
    s.strikes.push_back(Strike{ land_seconds(0), x, z, 104729u * ++s.strikes_asked + (uint32_t)r.storm_seed, false });
    return true;
}

}  // namespace daigame
