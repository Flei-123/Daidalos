// Scripts' `water` and `storm` (include/script/sea.inl).
#include "sea.hpp"
#include "storm.hpp"

#include "../game_state.hpp"
#include "../script_calls.hpp"

namespace daigame {
namespace {

void water_here(const CallArgs &a, std::vector<double> *out) {
    WaterPoint w;
    if (water_at((float)a.at(0), (float)a.at(1), &w)) *out = { w.y, w.rise, w.drift_x, w.drift_z };
}

void wind_here(const CallArgs &a, std::vector<double> *out) {
    const dai_vec3 wind = a.count < 3 ? storm_wind()
                                      : wind_at(dai_vec3{ (float)a.at(0), (float)a.at(1), (float)a.at(2) });
    *out = { wind.x, wind.y, wind.z };
}

double strength(const CallArgs &) { return storm_strength(); }
double blend(const CallArgs &a) { return blend_storm((float)a.at(0), a.at(1)); }
double strike(const CallArgs &a) { return strike_lightning((float)a.at(0), (float)a.at(1)); }

const NumberCall NUMBERS[] = { { "storm.strength", strength }, { "storm.blend", blend }, { "storm.strike", strike } };
const ListCall LISTS[] = { { "water.at", water_here }, { "storm.wind", wind_here } };

}  // namespace

CallTable sea_calls() {
    CallTable table;
    table.numbers = NUMBERS;
    table.number_count = sizeof(NUMBERS) / sizeof(NUMBERS[0]);
    table.lists = LISTS;
    table.list_count = sizeof(LISTS) / sizeof(LISTS[0]);
    return table;
}

}  // namespace daigame
