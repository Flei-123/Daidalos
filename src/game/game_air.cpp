// The painted sky and the air of a landscape (docs/LAND.md), moved by the time
// of the simulation like the water.
#include "game_state.hpp"

#include "dai_air.h"
#include "dai_sky.h"
#include "land/sky_stops.hpp"

namespace daigame {
namespace {

dai_vec3 times(const dai_vec3 &v, float k) { return dai_vec3{ v.x * k, v.y * k, v.z * k }; }
bool is_zero(const dai_vec3 &v) { return v.x == 0 && v.y == 0 && v.z == 0; }

// Towards what the node names, else to where the sun stands.
dai_vec3 toward(const dai_vec3 &named) { return is_zero(named) ? state().lights.shown.sun.to_sun : named; }

void read_stops(const dai_node_desc &r, const char *text, dai_sky_stop *stops, uint32_t *count) {
    std::string error;
    if (dailand::read_sky_stops(text, stops, count, &error)) return;
    std::string &reported = state().run.land.sky_error;
    if (reported != error) log("sky '%s': %s", r.name, error.c_str());
    reported = error;
}

// A sky without colours of its own goes from the horizon's fog to the light from above.
void plain_stops(const dai_environment &env, dai_painted_sky *sky) {
    sky->sunward_stops[0] = dai_sky_stop{ 0, env.fog_color };
    sky->sunward_stops[1] = dai_sky_stop{ 1, times(env.sky, env.ambient) };
    sky->sunward_count = 2;
}

void set_clouds(const dai_node_desc &r, double seconds, double late, dai_painted_sky *sky) {
    const LandRun &land = state().run.land;
    const float brightness = state().lights.shown.environment.sky_brightness;
    sky->clouds = r.sky_clouds;
    sky->heaps = r.sky_heaps;
    sky->cloud_low = times(r.sky_cloud_low, brightness);
    sky->cloud_low_up = r.sky_cloud_low_up;
    sky->cloud_high = times(r.sky_cloud_high, brightness);
    sky->cloud_high_up = r.sky_cloud_high_up;
    sky->cloud_drift = land.clouds.mean(r.sky_cloud_drift, late, seconds);
    sky->cloud_change = land.cloud_shapes.mean(dai_vec3{ r.sky_cloud_change, 0, 0 }, late, seconds).x;
}

dai_painted_sky show_sky(const dai_node_desc &r, double seconds, double late) {
    const dai_environment &env = state().lights.shown.environment;
    dai_painted_sky sky{};
    read_stops(r, r.sky_sunward, sky.sunward_stops, &sky.sunward_count);
    read_stops(r, r.sky_away, sky.away_stops, &sky.away_count);
    if (!sky.sunward_count) plain_stops(env, &sky);
    for (dai_sky_stop &stop : sky.sunward_stops) stop.color = times(stop.color, env.sky_brightness);
    for (dai_sky_stop &stop : sky.away_stops) stop.color = times(stop.color, env.sky_brightness);
    sky.sunward = toward(r.sky_toward);
    sky.glow_begins = r.sky_glow_begins;
    sky.glow_full = r.sky_glow_full;
    set_clouds(r, seconds, late, &sky);
    sky.stars = r.sky_stars * env.sky_brightness;
    sky.stars_up = r.sky_stars_up;
    sky.time = (float)seconds;
    dai_render_painted_sky(state().renderer, &sky);
    return sky;
}

// Haze without a colour of its own takes the sky's above the horizon: with any other
// distant mountains stand before the sky like cardboard.
void horizon_haze(const dai_painted_sky &sky, dai_air *air) {
    if (!sky.sunward_count) return;
    air->sunward_color = sky.sunward_stops[0].color;
    air->haze_color = sky.away_count ? sky.away_stops[0].color : air->sunward_color;
    air->sunward = sky.sunward;
}

void show_air(const dai_node_desc &r, const dai_painted_sky &sky, float level, double seconds, double late) {
    dai_air air{};
    air.haze = r.air_haze;
    air.haze_height = r.air_haze_height;
    air.haze_color = r.air_haze_color;
    if (is_zero(r.air_haze_color)) horizon_haze(sky, &air);
    if (!is_zero(r.air_sunward_color)) {
        air.sunward_color = r.air_sunward_color;
        air.sunward = toward(r.air_toward);
    }
    air.fog_level = level;
    air.banks = r.air_banks;
    air.bank_size = r.air_bank_size;
    air.drift = state().run.land.mist.mean(r.air_drift, late, seconds);
    air.time = (float)seconds;
    dai_render_air(state().renderer, &air);
}

}  // namespace

void apply_air(float alpha) {
    const LandRun &land = state().run.land;
    const double late = since_tick(alpha), seconds = land_seconds(late);
    dai_node_desc r{};
    dai_vec3 at{};
    dai_painted_sky sky{};
    if (land_record(land.sky, &r) && r.sky) sky = show_sky(r, seconds, late);
    else dai_render_painted_sky(state().renderer, nullptr);
    if (land_record(land.air, &r) && r.air && live_transform(land.air, &at, nullptr)) show_air(r, sky, at.y, seconds, late);
    else dai_render_air(state().renderer, nullptr);
}

}  // namespace daigame
