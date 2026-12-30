// A skeleton as local transforms, and what can be done to a sampled pose:
// reach a point with a limb, look at one, take the upper body from another clip.
#pragma once

#include "math.hpp"

#include <string>
#include <vector>

namespace daifigure {

struct Skeleton {
    std::vector<std::string> names;
    std::vector<int> parents;               // -1 = root
    int find(const std::string &name) const;
};

// 10 floats per node: position, rotation, scale (dai_model_pose_local).
struct Pose {
    std::vector<float> trs;
    dai_vec3 position(int node) const;
    void set_position(int node, dai_vec3 p);
    dai_quat rotation(int node) const;
    void set_rotation(int node, dai_quat q);
};

// Model space.
struct Placed {
    dai_vec3 position;
    dai_quat rotation;
    float scale = 1;            // uniform, foreign files scale whole armatures
};
Placed placed(const Skeleton &skeleton, const Pose &pose, int node);

// Turns `end` (ankle, wrist) back to a rotation in model space, after its leg has moved.
void turn_end(const Skeleton &skeleton, Pose *pose, int end, dai_quat wanted);

// Two bones (root-mid-end) so that `end` reaches `target`, the knee or elbow
// towards `bend`. Out of reach: stretched towards it.
void reach(const Skeleton &skeleton, Pose *pose, int root, int mid, int end, dai_vec3 target, dai_vec3 bend);

// A trailing leg is further from its foot than a standing one: lowers the whole
// skeleton, by at most `most`, until every (root, end) pair can reach its target.
struct Reach { int root, mid, end; dai_vec3 target; };
void settle(const Skeleton &skeleton, Pose *pose, const std::vector<Reach> &legs, float most);

// Turns `head` so that its `forward` (model space, bind pose) points at the target,
// by at most `limit` radians.
void look(const Skeleton &skeleton, Pose *pose, int head, dai_vec3 target, dai_vec3 forward, float limit);

// Everything from `from` downwards is taken from `other`.
void layer(const Skeleton &skeleton, Pose *pose, const Pose &other, int from);

}  // namespace daifigure
