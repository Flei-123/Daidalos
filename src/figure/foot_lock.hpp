// A foot that came down stays where it is in the world until its clip lifts it, or until
// it is left too far behind: then it is let go with a small step instead of being stretched.
#pragma once

#include "gait_measure.hpp"

namespace daifigure {

struct FootLock {
    bool held = false;
    int point = 0;                  // which sole point is pinned
    dai_vec3 anchor{};              // world: where that point stays
    float heading = 0;              // node yaw when it came down: a planted foot does not turn
    float turn = 0;                 // yaw the foot is turned back by, about its ankle
    float leaving_turn = 0;
    dai_vec3 offset{};              // world, over the floor; y is only the lift of a step
    dai_vec3 leaving{};             // the offset dying out since the foot was let go
    float since = 0, span = 0;      // s
    float lift = 0;                 // m, only a forced step comes off the ground
};

// One tick of one foot, everything in the world.
struct FootTick {
    SolePoints sole;                // where the clip alone would have it
    int point = 0;                  // support_point()
    bool planted = false;
    bool carried = false;           // the node stands: what moves it takes its feet along
    dai_vec3 moved{};               // the node since the last tick
    float node_heading = 0;         // yaw, radians
    float limit = 0;                // m the foot may be left behind
    bool beyond = false;            // the leg cannot reach the anchor
    bool may_step = true;           // no other foot is in the air to make room
    float lift = 0, dt = 0;
    float air = 1e9f;               // s until the clip plants this foot again; only read while it is lifted
};

void hold_foot(FootLock *lock, const FootTick &tick);
// Offset of the ankle and turn of the foot for a picture between ticks: a held foot stays
// exactly on its anchor.
struct FootShift { dai_vec3 offset; float turn; };
FootShift foot_shift(const FootLock &lock, const SolePoints &sole, float node_heading);
inline bool foot_stepping(const FootLock &lock) { return lock.lift > 0 && lock.since < lock.span; }

}  // namespace daifigure
