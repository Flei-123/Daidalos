// Riding on moving floors: whoever stands on a body physics does not move goes
// where it goes. Engine types only, so the game, tests and tools share it.
#pragma once

#include "daidalos.h"

#include <cstdint>
#include <map>
#include <vector>

namespace dairide {

// One node with a body; `id` must be stable across rebuilds of the body.
struct Body {
    uint32_t id;
    dai_body body;
};

struct Pose {
    dai_vec3 position{};
    dai_quat rotation{ 0, 0, 0, 1 };
};

struct Floor {
    Pose start;             // at the beginning of the tick, for its velocity
    Pose seen;              // where the riders were last brought to
};

struct Rider {
    uint32_t floor = 0;     // id of the node it stands on, 0 = in the air or on the terrain
    bool standing = false;
    bool figure = false;    // a script steers it: stays upright on a tilting floor
    dai_vec3 normal{ 0, 1, 0 };     // of the surface it stands on
    dai_vec3 anchor{};              // where a figure stands, in the frame of the floor
    bool anchored = false;
    dai_vec3 momentum{};    // speed of the floor it left; scripts do not see it
    dai_vec3 before{};      // the step: where a figure was ...
    dai_vec3 moved{};       // ... and how far it came, as its velocity only says what a script wants of it
    dai_body slick = 0;     // the body whose friction is taken away while it is in the air ...
    dai_surface surface{};  // ... and what it gets back on the ground
    float turn = 0;         // radians the floor has turned it, until a script takes it
};

// A floor physics moves by velocity, held still during one step.
struct Held {
    dai_body body;
    dai_vec3 linear, angular;
};

struct State {
    std::map<uint32_t, Floor> floors;   // ordered: the simulation must not depend on hashing
    std::map<uint32_t, Rider> riders;
    std::vector<Held> held;
};

void begin_tick(State &state);

// Around dai_step: a velocity-driven floor under a rider is moved by us, not by
// the solver, or its friction would drag the rider a second time.
void hold_floors(State &state, dai_world *world, const std::vector<Body> &bodies);
void release_floors(State &state, dai_world *world, float dt);

// Right before and after dai_step, while the floors are held: how far each figure walks on its floor.
void before_step(State &state, dai_world *world, const std::vector<Body> &bodies);
void after_step(State &state, dai_world *world, const std::vector<Body> &bodies);

// Moves riders by what their floors moved since the last call.
void carry(State &state, dai_world *world, const std::vector<Body> &bodies);

// After the last carry of a tick: who stands on what, jumping off and landing.
void settle(State &state, dai_world *world, const std::vector<Body> &bodies, float dt);

// Velocity of the point `at` of a floor over this tick.
dai_vec3 floor_velocity(const State &state, uint32_t floor, dai_vec3 at, float dt);

}  // namespace dairide
