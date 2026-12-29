// Weight: a body leans into what it speeds up towards (and so into a curve), and
// rocks back from a blow. A layer over any clip.
#pragma once

#include "spring.hpp"

namespace daifigure {

struct LeanState {
    dai_vec3 position{ 0, 0, 0 }, velocity{ 0, 0, 0 };
    float pitch = 0, roll = 0, pitch_speed = 0, roll_speed = 0;
    int seen = 0;               // steps since a start: speed needs two, its change three
};

void lean_step(const Root &root, float dt, LeanState *state);
void lean_push(LeanState *state, const Root &root, dai_vec3 velocity);
// Turns `joint` (the spine) and with it everything above it.
void lean_apply(const Skeleton &skeleton, const LeanState &state, int joint, Pose *pose);

}  // namespace daifigure
