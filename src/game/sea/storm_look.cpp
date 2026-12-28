// What a storm does to light, rain, clouds and smoke. The scene says how it looks in calm
// weather; this bends it.
#include "storm.hpp"

#include "../game_state.hpp"

#include "dai_sky.h"
#include "dai_storm.h"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const float DARKER = 0.45f, SUN_LEFT = 0.12f;   // the clouds of a hurricane: share of the sky's light taken, of the sun's left
const float SECOND_DECK = 0.85f;        // of the sky behind the gaps of a hurricane's clouds: more cloud, not clear night
const float CLOUD_HEIGHT = 700;         // metres; the sky counts its drift in these
const float CLOUDS_CHURN = 0.02f;
const float ROOF = 25;                  // metres above an emitter in which something shelters it
const float SHELTERED = 0.06f;
const float STRIKE_LIGHT = 3.6f, STRIKE_HALF = 1100.0f;     // of a strike overhead, and metres at which half is left
const float CLOUD_LIGHT = 0.55f, BOLT_LIGHT = 9.0f;
const float LIGHT_FROM = 600.0f;        // metres above the ground from which a strike shines
const float FROM_ALL_SIDES = 0.05f;     // of a strike's light, thrown back by the clouds
const dai_vec3 STRIKE_COLOR = { 0.72f, 0.82f, 1.0f };
const float HIDDEN_BOLTS = 0.4f;        // share of the strikes that stay in the clouds

dai_vec3 times(const dai_vec3 &v, float k) { return dai_vec3{ v.x * k, v.y * k, v.z * k }; }
dai_vec3 plus(const dai_vec3 &a, const dai_vec3 &b, float k) {
    return dai_vec3{ a.x + b.x * k, a.y + b.y * k, a.z + b.z * k };
}

float darkening(float strength) { return 1 - DARKER * strength; }

dai_vec3 eye() {
    const State &g = state();
    return g.has_viewer ? g.viewer : game_camera().eye;
}

struct Flash { float light = 0; dai_vec3 toward{}; float bolt = 0, shape = 0; };

bool has_painted_sky() {
    dai_node_desc r{};
    return land_record(state().run.land.sky, &r) && r.sky;
}

// The brightest strike of this moment as seen from the eye.
Flash flash_at(double seconds) {
    Flash best;
    const dai_vec3 from = eye();
    for (const Strike &s : state().run.land.weather.strikes) {
        const float now = strike_brightness(s, seconds);
        if (now <= 0) continue;
        const dai_vec3 toward{ s.x - from.x, LIGHT_FROM, s.z - from.z };
        const float away = std::hypot(toward.x, toward.z), light = now / (1 + away * away / (STRIKE_HALF * STRIKE_HALF));
        if (light <= best.light) continue;
        best = Flash{ light, toward, chance(s.seed, 30) < HIDDEN_BOLTS ? 0 : now, chance(s.seed, 31) };
    }
    return best;
}

// While a strike is brighter than the sun or moon it takes that place, shadows and all.
void light_strike(const Flash &flash, SceneLight *light) {
    const float strength = flash.light * STRIKE_LIGHT;
    dai_environment &env = light->environment;
    env.sky = plus(env.sky, STRIKE_COLOR, strength * FROM_ALL_SIDES);
    env.fog_color = plus(env.fog_color, STRIKE_COLOR, strength * FROM_ALL_SIDES * 0.5f);
    if (strength <= light->sun.intensity) return;
    const float far = std::sqrt(flash.toward.x * flash.toward.x + flash.toward.y * flash.toward.y +
                                flash.toward.z * flash.toward.z);
    light->sun.to_sun = times(flash.toward, 1 / std::max(far, 1.0f));
    light->sun.color = STRIKE_COLOR;
    light->sun.intensity = strength;
}

void show_strike(const Flash &flash) {
    dai_lightning shown{};
    shown.toward = flash.toward;
    shown.glow = flash.light * CLOUD_LIGHT;
    shown.bolt = flash.bolt * BOLT_LIGHT;
    shown.shape = flash.shape;
    dai_render_lightning(state().renderer, flash.light > 0 ? &shown : nullptr);
}

}  // namespace

void light_storm(double late, SceneLight *light) {
    const StormRun &s = state().run.land.weather;
    dai_node_desc r{};
    if (!s.active || !land_record(state().run.land.storm, &r)) {
        release_storm_look();
        return;
    }
    dai_environment &env = light->environment;
    const float dark = darkening(s.strength);
    env.sky = times(env.sky, dark);
    env.fog_color = times(env.fog_color, dark);
    // below a painted sky it is the air that thickens, in the colours of that sky
    if (!has_painted_sky()) env.fog += storm_haze();
    // `soaked` follows the rain; the rain itself is at once what the strength says
    env.rain = std::max(env.rain, storm_rain(r));
    env.wet = std::max(env.wet, std::max(0.0f, s.soaked));
    light->sun.intensity *= SUN_LEFT + (1 - SUN_LEFT) * (1 - s.strength);
    dai_render_rain_wind(state().renderer, dai_vec2{ s.wind.x, s.wind.z },
                         dai_vec2{ (float)(s.rain_x + s.wind.x * late), (float)(s.rain_z + s.wind.z * late) });
    const Flash flash = flash_at(land_seconds(late));
    if (flash.light > 0) light_strike(flash, light);
    show_strike(flash);
}

void release_storm_look() {
    dai_render_rain_wind(state().renderer, dai_vec2{ 0, 0 }, dai_vec2{ 0, 0 });
    dai_render_lightning(state().renderer, nullptr);
}

float storm_haze() {
    dai_node_desc r{};
    const float strength = storm_strength();
    return land_record(state().run.land.storm, &r) ? r.storm_fog * strength * strength : 0;
}

void cloud_storm(dai_painted_sky *sky) {
    const StormRun &s = state().run.land.weather;
    if (!s.active) return;
    const float dark = darkening(s.strength), closed = std::min(1.0f, s.strength * 1.25f);
    sky->cloud_low = times(sky->cloud_low, dark);
    const float behind = SECOND_DECK * closed * closed;
    const auto cover = [&](dai_sky_stop &stop) {
        stop.color = plus(times(stop.color, dark * (1 - behind)), sky->cloud_low, behind);
    };
    for (dai_sky_stop &stop : sky->sunward_stops) cover(stop);
    for (dai_sky_stop &stop : sky->away_stops) cover(stop);
    sky->cloud_high = times(sky->cloud_high, dark);
    sky->clouds = std::max(sky->clouds, closed);
    sky->heaps = std::max(sky->heaps, closed);
    sky->stars *= (1 - closed) * (1 - closed);
}

dai_vec3 cloud_speed(const dai_node_desc &sky) { return plus(sky.sky_cloud_drift, storm_wind(), 1 / CLOUD_HEIGHT); }
float cloud_change(const dai_node_desc &sky) { return sky.sky_cloud_change + CLOUDS_CHURN * storm_strength(); }

dai_vec3 wind_at(dai_vec3 place) {
    if (!state().run.land.weather.active) return dai_vec3{ 0, 0, 0 };
    dai_ray_hit hit{};
    const bool roof = dai_raycast(state().world, place, dai_vec3{ 0, 1, 0 }, ROOF, &hit);
    return times(storm_wind(), roof ? SHELTERED : 1.0f);
}

}  // namespace daigame
