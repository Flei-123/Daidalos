// Inertialization (Bollo, GDC 2018): a clip switches at once, and the difference to
// the pose it left dies out along a quintic that keeps its speed. No crossfade, so
// only one clip is shown and nothing stops dead or jerks.
#pragma once

#include "rig.hpp"

namespace daifigure {

// What the two clips showed at the switch and one step before it.
struct Switch {
    Pose from, from_before, to, to_before;
    float step = 0;             // seconds between "before" and the switch
};

// An offset `x0` moving at `v0` (negative: shrinking), `since` seconds later;
// gone after `length` seconds, or sooner when it is already on its way.
float decayed(float x0, float v0, float since, float length);

// `pose` is the new clip `since` seconds after the switch.
void inertialize(const Switch &at, float since, float length, Pose *pose);

}  // namespace daifigure
