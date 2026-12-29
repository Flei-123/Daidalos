// What kit.clip plays through: poses of skinned models. Without a renderer there
// are no models, so a headless run answers 0 and shows nothing.
#include "game_state.hpp"
#include "script_calls.hpp"
#include "secondary.hpp"
#include "staging.hpp"

namespace daigame {
namespace {

// text: the clip; values: node, seconds into it, 1 = the script set the pace itself.
double pose(const CallArgs &a) {
    const dai_node node = (dai_node)(uint32_t)a.at(0);
    if (!set_pose(node, a.text, (float)a.at(1))) return 0;
    if (a.at(2) != 0) keep_clip_time(node);
    return 1;
}

// text: the clip switched from; values: node, where it was, seconds since, seconds it takes.
double pose_from(const CallArgs &a) {
    const float since = (float)a.at(2);
    return fade_from((dai_node)(uint32_t)a.at(0), a.text, (float)a.at(1), 0, since, (float)a.at(3)) ? 1 : 0;
}

// values: node, velocity of the blow in the world (x y z).
double pose_push(const CallArgs &a) {
    return push_body((dai_node)(uint32_t)a.at(0), { (float)a.at(1), (float)a.at(2), (float)a.at(3) }) ? 1 : 0;
}

// text: the clip of the upper body; values: node, seconds into it.
double pose_upper(const CallArgs &a) {
    return set_upper((dai_node)(uint32_t)a.at(0), a.text, (float)a.at(1)) ? 1 : 0;
}

double clip_length(const CallArgs &a) { return clip_seconds((dai_node)(uint32_t)a.at(0), a.text); }

const NumberCall CALLS[] = { { "pose", pose }, { "pose.from", pose_from }, { "pose.push", pose_push },
                             { "pose.upper", pose_upper }, { "clip.length", clip_length } };

}  // namespace

CallTable pose_calls() {
    CallTable table;
    table.numbers = CALLS;
    table.number_count = sizeof(CALLS) / sizeof(CALLS[0]);
    return table;
}

}  // namespace daigame
