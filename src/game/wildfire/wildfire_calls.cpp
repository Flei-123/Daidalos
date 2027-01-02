// Scripts' `kit.wildfire` and `kit.crater` (include/kit/destruction.inl).
#include "wildfire.hpp"

#include "../land_edit.hpp"
#include "../script_calls.hpp"
#include "../game_state.hpp"

namespace daigame {
namespace {

double make(const CallArgs &a) {
    daifire::Rules rules;
    if (a.at(3) > 0) rules.speed = (float)a.at(3);
    if (a.at(4) > 0) rules.burns = (float)a.at(4);
    rules.wind_x = (float)a.at(5);
    rules.wind_z = (float)a.at(6);
    rules.seed = state().options.seed + 1;
    return make_wildfire((float)a.at(0), (float)a.at(1), (float)a.at(2), rules, a.text);
}

double ignite(const CallArgs &a) { return ignite_at((float)a.at(0), (float)a.at(1)); }

// burning, burnt cells
void stats(const CallArgs &, std::vector<double> *out) {
    double burning = 0, burnt = 0;
    for (const Wildfire &fire : state().run.wildfire.fires) {
        burning += fire.grid.burning();
        burnt += fire.grid.burnt();
    }
    *out = { burning, burnt };
}

double crater(const CallArgs &a) {
    return dig_crater((float)a.at(0), (float)a.at(1), (float)a.at(2), (float)a.at(3), a.text);
}

const NumberCall NUMBERS[] = { { "fire.make", make }, { "fire.ignite", ignite }, { "land.crater", crater } };
const ListCall LISTS[] = { { "fire.stats", stats } };

}  // namespace

CallTable wildfire_calls() {
    CallTable table;
    table.numbers = NUMBERS;
    table.number_count = sizeof(NUMBERS) / sizeof(NUMBERS[0]);
    table.lists = LISTS;
    table.list_count = sizeof(LISTS) / sizeof(LISTS[0]);
    return table;
}

}  // namespace daigame
