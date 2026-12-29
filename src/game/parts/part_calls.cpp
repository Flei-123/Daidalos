// kit.parts: what behaviours ask of the parts of the world.
#include "parts.hpp"
#include "../game_state.hpp"
#include "../script_calls.hpp"

namespace daigame {
namespace {

Part *asked_part(const CallArgs &a) {
    Part *part = part_named(a.text);
    if (!part) record_script_error("kit.parts", "frame", std::string("no part '") + a.text + "'");
    return part;
}

double ask(const CallArgs &a, int wish) {
    if (Part *part = asked_part(a)) part->asked = wish;
    return 0;
}

double load(const CallArgs &a) { return ask(a, 1); }
double unload(const CallArgs &a) { return ask(a, 0); }
double by_distance(const CallArgs &a) { return ask(a, -1); }

// 0 gone, 1 on its way, 2 there, -1 broken or unknown
double stage_of(const CallArgs &a) {
    const Part *part = asked_part(a);
    if (!part || part->stage == PartStage::FAILED) return -1;
    if (part->stage == PartStage::UNLOADED) return 0;
    return part->stage == PartStage::READY ? 2 : 1;
}

double waits(const CallArgs &) { return state().run.parts.late; }

const NumberCall CALLS[] = {
    { "part.load", load },   { "part.unload", unload }, { "part.auto", by_distance },
    { "part.state", stage_of }, { "part.waits", waits },
};

}  // namespace

CallTable part_calls() {
    CallTable table;
    table.numbers = CALLS;
    table.number_count = sizeof(CALLS) / sizeof(CALLS[0]);
    return table;
}

}  // namespace daigame
