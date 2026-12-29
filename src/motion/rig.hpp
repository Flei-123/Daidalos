// A posable node tree with its rest pose, and which nodes are which house joint.
// Sources of motions and the figures they are put on are both a Rig.
#ifndef DAI_MOTION_RIG_HPP
#define DAI_MOTION_RIG_HPP

#include "math.hpp"
#include "names.hpp"

#include <string>
#include <vector>

namespace daimotion {

struct RigNode {
    std::string name;
    int         parent = -1;   /* parents come before their children */
    V3          pos;           /* rest, in the space of the model */
    Quat        rot;           /* rest, in the space of the model */
    double      radius = 0;    /* thickness of the body around it, 0 = unknown */
    double      scale = 1;     /* model units per unit of its local translation */
};

struct Rig {
    std::vector<RigNode> nodes;
    NameMap              map;

    int node(int house) const { return map.node_of[house]; }
    int node(const char *house) const;
    V3  at(const char *house) const;   /* rest position, origin when missing */
};

/* One moment: every node in model space. */
struct Pose {
    std::vector<V3>   pos;
    std::vector<Quat> rot;
};

/* Maps the names and checks that the required joints are there. */
bool finish_rig(Rig &rig, std::string *err);

/* Rotation that turns model space so that the figure's left is +X and up is +Y. */
Quat facing(const Rig &rig);
void turn_rig(Rig &rig, const Quat &turn);

/* Per house joint the turn about the model axes that takes the rest pose into the
 * T pose, read from the joint positions. Identity where there is no joint. */
std::vector<Quat> t_pose(const Rig &rig);

/* Hip height above the floor: the unit hips travel is stored in. */
double hip_height(const Rig &rig);

} // namespace daimotion

#endif
