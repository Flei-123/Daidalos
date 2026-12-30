// The legs of a model, found by what its joints are (two or four, whatever they are called),
// and the lock offsets put on them.
#ifndef DAI_GAME_WALK_LEGS_HPP
#define DAI_GAME_WALK_LEGS_HPP

#include "../../figure/foot_lock.hpp"
#include "../../figure/gait_measure.hpp"
#include "../../figure/rig.hpp"

#include "dai_gltf.h"

#include <vector>

namespace daigame {

struct ModelLeg {
    int root = -1, mid = -1, end = -1, tip = -1;
    float length = 0;               // model units, thigh plus shin
    float rest_height = 0;          // of `end` in the bind pose
};

// Hind left, hind right, then front left, front right when the arms stand on the floor.
std::vector<ModelLeg> model_legs(dai_model *model);
daifigure::SolePoints sole_points(const daifigure::Skeleton &skeleton, const daifigure::Pose &pose, const ModelLeg &leg);
// Moves each leg's end by its offset (model units) with two bone IK and turns the foot by
// its yaw, the hips coming down a little if need be.
void move_legs(const daifigure::Skeleton &skeleton, const std::vector<ModelLeg> &legs,
               const std::vector<daifigure::FootShift> &shifts, daifigure::Pose *pose);

const float MOST_HIP_DROP = 0.25f;     // of the leg length

}  // namespace daigame

#endif
