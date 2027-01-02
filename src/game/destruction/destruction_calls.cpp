// Scripts' `kit.breakable` (include/kit/destruction.inl).
#include "breakable.hpp"

#include "../script_calls.hpp"
#include "../game_state.hpp"

#include <algorithm>

namespace daigame {
namespace {

double make(const CallArgs &a) {
    return make_breakable((dai_node)(uint32_t)a.at(0), (float)a.at(1), (float)a.at(2), (dai_node)(uint32_t)a.at(3));
}

double hit(const CallArgs &a) {
    return hit_breakables({ (float)a.at(0), (float)a.at(1), (float)a.at(2) }, (float)a.at(3), (float)a.at(4));
}

// standing, fallen, crumbled, waiting, bodies, highest moving chunk (m), rubble bits, dust clouds
void stats(const CallArgs &, std::vector<double> *out) {
    const DestructionRun &run = state().run.destruction;
    double standing = 0;
    for (const Structure &s : run.structures)
        for (uint32_t i = 0; i < s.frame.size(); ++i) standing += s.frame.alive(i);
    double highest = 0;
    for (const Chunk &chunk : run.chunks) {
        dai_transform t{};
        if (!chunk.resting && chunk.body != DAI_INVALID_BODY && dai_body_get(state().world, chunk.body, &t) == DAI_OK)
            highest = std::max(highest, (double)t.position.y);
    }
    *out = { standing, (double)run.fallen, (double)run.crumbled, (double)run.waiting.size(),
             (double)run.bodies, highest, (double)run.rubble.bits.size(), (double)run.clouds };
}

const NumberCall NUMBERS[] = { { "break.make", make }, { "break.hit", hit } };
const ListCall LISTS[] = { { "break.stats", stats } };

}  // namespace

CallTable destruction_calls() {
    CallTable table;
    table.numbers = NUMBERS;
    table.number_count = sizeof(NUMBERS) / sizeof(NUMBERS[0]);
    table.lists = LISTS;
    table.list_count = sizeof(LISTS) / sizeof(LISTS[0]);
    return table;
}

}  // namespace daigame
