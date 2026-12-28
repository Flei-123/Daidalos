// What input.pad() in a behaviour answers.
#include "game_state.hpp"
#include "script_calls.hpp"

namespace daigame {
namespace {

void pad_state(const CallArgs &, std::vector<double> *out) {
    const PadState pad = cutscene_holds_input() ? PadState{} : state().input.pad;
    out->push_back(pad.connected ? 1 : 0);
    for (float v : pad.axes) out->push_back(v);
}

const ListCall LISTS[] = { { "pad", pad_state } };

}  // namespace

CallTable pad_calls() {
    CallTable table;
    table.lists = LISTS;
    table.list_count = sizeof(LISTS) / sizeof(LISTS[0]);
    return table;
}

}  // namespace daigame
