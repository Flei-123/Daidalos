// Which waves the scene has now, for whoever asks how high the water is and for the eye.
#include "sea.hpp"
#include "storm.hpp"

#include "../game_state.hpp"
#include "../staging.hpp"

#include "dai_sea.h"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const float CALM_HEIGHT = 0.04f, CALM_LENGTH = 0.17f;       // shares that are left at strength 0
const float USUAL_STEEPNESS = 0.053f;       // height over length of a storm sea
const float CALM_DEPTH = 0.9f;              // wave heights of water below which waves get lower

// Waves grow with the square of the wind, nearly.
daisea::SeaState state_of(const dai_node_desc &r) {
    daisea::SeaState s;
    const bool storm = state().run.land.weather.active;
    const float strength = storm ? storm_strength() : 1.0f;
    const float height = r.water_sea_height, length = r.water_sea_length > 0 ? r.water_sea_length : height / USUAL_STEEPNESS;
    s.height = height * (CALM_HEIGHT + (1 - CALM_HEIGHT) * std::pow(strength, 1.5f));
    s.length = length * (CALM_LENGTH + (1 - CALM_LENGTH) * std::pow(strength, 0.8f));
    dai_node_desc weather{};
    // the wind of the node, not the gusts of now: waves are slow to turn
    const dai_vec3 way = storm && land_record(state().run.land.storm, &weather) ? weather.storm_wind : r.water_flow;
    s.toward_x = way.x;
    s.toward_z = way.z;
    return s;
}

// The waves as they are now, or null for a level lake.
daisea::Field *current_field() {
    dai_node_desc r{};
    if (!land_record(state().run.land.water, &r) || !r.water || r.water_sea_height <= 0) return nullptr;
    SeaCache &sea = state().sea;
    if (!sea.field) sea.field.reset(new daisea::Field());
    sea.field->set(state_of(r));
    return sea.field.get();
}

// 1 in deep water, 0 at the shore; shaders/include/sea.glsl does the same.
float strength_at(float x, float z, float level, float height) {
    float bed = 0;
    if (!ground_height(x, z, &bed)) return 1;
    return std::min(1.0f, std::max(0.0f, (level - bed) / (CALM_DEPTH * height)));
}

float foam_of(const daisea::SeaState &s) {
    if (state().run.land.weather.active) return std::pow(storm_strength(), 1.3f);
    return std::min(1.0f, s.height / 9.0f);
}

void hand_over(const daisea::Field &field, const daisea::Picture &picture) {
    dai_sea_desc d{};
    d.side = daisea::SIDE;
    for (int t = 0; t < daisea::TILES; ++t) {
        d.metres[t] = daisea::TILE[t].metres;
        d.turn[t] = daisea::TILE[t].turn;
    }
    d.moved = picture.moved();
    d.slopes = picture.slopes();
    d.height = field.state().height;
    d.foam = foam_of(field.state());
    d.calm_depth = CALM_DEPTH * d.height;
    dai_render_sea(state().renderer, &d);
}

}  // namespace

bool water_at(float x, float z, WaterPoint *out) {
    dai_water_desc water{};
    if (!water_now(&water)) return false;
    if (x < water.min_x || x > water.max_x || z < water.min_z || z > water.max_z) return false;
    *out = WaterPoint();
    out->y = water.level;
    daisea::Field *field = current_field();
    if (!field) return true;
    const daisea::SurfacePoint p = daisea::surface_at(field->at(std::max(0.0, land_seconds(since_tick(1)))), x, z);
    const float strength = strength_at(x, z, water.level, field->state().height);
    out->y += p.y * strength;
    out->rise = p.rise * strength;
    out->drift_x = p.drift_x * strength;
    out->drift_z = p.drift_z * strength;
    return true;
}

float sea_height() {
    const daisea::Field *field = current_field();
    return field ? field->state().height : 0;
}

void apply_sea(const dai_water_desc *water, float alpha) {
    daisea::Field *field = water ? current_field() : nullptr;
    if (!field) {
        dai_render_sea(state().renderer, nullptr);
        state().sea.shown = -1;
        return;
    }
    SeaCache &sea = state().sea;
    const double now = std::max(0.0, land_seconds(since_tick(alpha)));
    if (sea.shown == now && sea.shown_revision == field->revision()) return;    // a pause, or a second view
    if (!sea.picture) sea.picture.reset(new daisea::Picture());
    // a live game draws between two ticks, and both are known already
    const bool between = state().run.land.moment == 0 && run_tick() > 0;
    if (between) sea.picture->draw(field, (double)(run_tick() - 1) * tick_seconds(), land_seconds(0), alpha);
    else sea.picture->draw(field, now, now, 0);
    hand_over(*field, *sea.picture);
    sea.shown = now;
    sea.shown_revision = field->revision();
}

void release_sea() {
    if (state().renderer) dai_render_sea(state().renderer, nullptr);
    state().sea = SeaCache();
}

}  // namespace daigame
