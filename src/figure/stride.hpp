// Walking by distance: a walk clip is played by the way its figure has covered, and a
// figure that stops finishes with one closing step per foot into its stand.
#pragma once

#include "rig.hpp"

namespace daifigure {

const float STEP_SECONDS = 0.28f;       // one foot of the closing step

struct Walk {
    float covered = 0;          // m along the way of the clip, negative when walking backwards
    float rate = 0;             // m/s of the last tick
    float standing = 0;         // s since it last moved
    float going = 0;            // s since it set off
    bool walked = false;        // moved at least once
};

// One tick: `along` is the signed way of the node in model metres.
void walk_step(Walk *walk, float along, float dt);
bool walk_moving(const Walk &walk);

// The legs of one side by their joint numbers.
struct Leg { int thigh = -1, knee = -1, ankle = -1; };
bool legs_of(const Skeleton &skeleton, Leg legs[2]);

// Turns `stand` (in: the pose to end in) into the moment `since` seconds after the stop in pose
// `walked`: planted feet stay where they are, the other one is lifted over to its place.
void closing_step(const Skeleton &skeleton, const Pose &walked, float since, Pose *stand);
// Seconds after the stop at which each foot (left, right) comes down, below 0 = it need not move.
void closing_landings(const Skeleton &skeleton, const Pose &walked, const Pose &stand, float out[2]);

// Every transform of `pose` moved `share` of the way towards `other`.
void blend(Pose *pose, const Pose &other, float share);

}  // namespace daifigure
