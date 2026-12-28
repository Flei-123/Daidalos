// kit.powered and kit.power.* (include/kit/power.inl).
#include "../game_state.hpp"
#include "../script_calls.hpp"

namespace daigame {
namespace {

dai_node asked(const CallArgs &a) { return (dai_node)(uint32_t)a.at(0); }

const daipower::Memory *memory_of(const CallArgs &a) {
    const auto &memory = state().run.power.memory;
    const auto found = memory.find(asked(a));
    return found == memory.end() ? nullptr : &found->second;
}

double powered(const CallArgs &a) { return node_powered(asked(a)) ? 1 : 0; }
double level_of(const CallArgs &a) { return power_level(asked(a)); }
double tripped(const CallArgs &a) { return memory_of(a) && memory_of(a)->tripped ? 1 : 0; }
double demand(const CallArgs &a) { return memory_of(a) ? memory_of(a)->demand : 0; }

// Puts a blown fuse back; it blows again at once while the overload stays.
double reset(const CallArgs &a) {
    const auto found = state().run.power.memory.find(asked(a));
    if (found != state().run.power.memory.end()) found->second.tripped = false;
    return 0;
}

double battery_left(const CallArgs &a) {
    dai_node_desc r{};
    if (dai_doc_get(state().doc, asked(a), &r) != DAI_OK || r.power_battery <= 0) return 0;
    const double used = memory_of(a) ? memory_of(a)->drained * tick_seconds() : 0;
    return r.power_battery > used ? r.power_battery - used : 0;
}

const NumberCall CALLS[] = {
    { "powered", powered },       { "power_level", level_of },
    { "power_tripped", tripped }, { "power_demand", demand },
    { "power_reset", reset },     { "power_battery", battery_left },
};

}  // namespace

CallTable power_calls() {
    CallTable table;
    table.numbers = CALLS;
    table.number_count = sizeof(CALLS) / sizeof(CALLS[0]);
    return table;
}

}  // namespace daigame
