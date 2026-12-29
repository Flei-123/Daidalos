// Scripts' `water.depth`, `water.room`, `water.fill` and the openings
// (include/script/sea.inl).
#include "game_flood.hpp"

#include "../script_calls.hpp"
#include "../game_state.hpp"

namespace daigame {
namespace {

dai_node asked(const CallArgs &a) { return (dai_node)(uint32_t)a.at(0); }

void depth_here(const CallArgs &a, std::vector<double> *out) {
    float depth = 0;
    if (water_depth_at({ (float)a.at(0), (float)a.at(1), (float)a.at(2) }, &depth)) *out = { depth };
}

void opening_now(const CallArgs &a, std::vector<double> *out) {
    const auto &openings = state().run.flood.openings;
    const auto found = openings.find(asked(a));
    if (found != openings.end())
        *out = { found->second.flow, found->second.load, found->second.held ? 1.0 : 0.0 };
}

double level_of(const CallArgs &a) { return room_water(asked(a)); }
double fill(const CallArgs &a) { set_room_water(asked(a), (float)a.at(1)); return 0; }

const NumberCall NUMBERS[] = { { "water.room", level_of }, { "water.fill", fill } };
const ListCall LISTS[] = { { "water.depth", depth_here }, { "water.opening", opening_now } };

}  // namespace

CallTable flood_calls() {
    CallTable table;
    table.numbers = NUMBERS;
    table.number_count = sizeof(NUMBERS) / sizeof(NUMBERS[0]);
    table.lists = LISTS;
    table.list_count = sizeof(LISTS) / sizeof(LISTS[0]);
    return table;
}

}  // namespace daigame
