// What kit.clip plays through: poses of skinned models. Without a renderer there
// are no models, so a headless run answers 0 and shows nothing.
#include "game_state.hpp"
#include "script_calls.hpp"
#include "staging.hpp"

namespace daigame {
namespace {

// text: the clip; values: node, seconds into it.
double pose(const CallArgs &a) {
    return set_pose((dai_node)(uint32_t)a.at(0), a.text, (float)a.at(1)) ? 1 : 0;
}

// text: the clip fading out; values: node, seconds into it, weight of the new one.
double pose_from(const CallArgs &a) {
    return fade_from((dai_node)(uint32_t)a.at(0), a.text, (float)a.at(1), (float)a.at(2)) ? 1 : 0;
}

// text: the clip of the upper body; values: node, seconds into it.
double pose_upper(const CallArgs &a) {
    return set_upper((dai_node)(uint32_t)a.at(0), a.text, (float)a.at(1)) ? 1 : 0;
}

double clip_length(const CallArgs &a) { return clip_seconds((dai_node)(uint32_t)a.at(0), a.text); }

const NumberCall CALLS[] = { { "pose", pose }, { "pose.from", pose_from },
                             { "pose.upper", pose_upper }, { "clip.length", clip_length } };

}  // namespace

CallTable pose_calls() {
    CallTable table;
    table.numbers = CALLS;
    table.number_count = sizeof(CALLS) / sizeof(CALLS[0]);
    return table;
}

}  // namespace daigame
