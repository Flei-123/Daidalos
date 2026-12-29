// Joint chains that swing after the pose (hair, cloth, tails), after VRM SpringBone:
// a damped point per joint tail, pushed out of body capsules. A pure function of the
// poses and the fixed step, so the same run swings the same way.
#pragma once

#include "rig.hpp"

#include <functional>

namespace daifigure {

struct SpringKind {
    const char *prefix;         // joints whose name starts with this form chains
    float frequency;            // rad/s towards the animated pose
    float drag;                 // share of the speed lost per step
    float gravity;              // of the real one; the authored shape already hangs
    float limit;                // radians away from the animated direction
};

struct Chain {
    const SpringKind *kind = nullptr;
    std::vector<int> joints;    // root to tip
};

struct Capsule {
    int from = -1, to = -1;     // joints
    float radius = 0;           // model units
};

struct SpringRig {
    std::vector<Chain> chains;  // a branch comes after the chain it grows from
    std::vector<Capsule> capsules;
    bool empty() const { return chains.empty(); }
};

// Where the model stands.
struct Root {
    dai_vec3 position{ 0, 0, 0 };
    dai_quat rotation{ 0, 0, 0, 1 };
    float scale = 1;
};

struct SpringState {
    std::vector<dai_vec3> tail, before;     // world, one per chain joint
    std::vector<dai_quat> turn;             // on top of the animated local rotation
    dai_vec3 root{ 0, 0, 0 };
};

// Chains by joint name; a capsule along every other bone `radius_of(joint)` knows.
SpringRig spring_rig(const Skeleton &skeleton, const std::function<float(int)> &radius_of);

void spring_step(const SpringRig &rig, const Skeleton &skeleton, const Pose &animated, const Root &root, float dt,
                 SpringState *state);

// Lays the swing of the last step onto a pose.
void spring_apply(const SpringRig &rig, const SpringState &state, Pose *pose);

// A blow: every tail gets this world velocity on top.
void spring_push(SpringState *state, dai_vec3 velocity, float dt);

}  // namespace daifigure
