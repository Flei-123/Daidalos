// Joints with a position and a radius. The same skeleton grows the body, binds
// the skin and carries the animation clips.
#ifndef DAI_MODELLING_SKELETON_HPP
#define DAI_MODELLING_SKELETON_HPP

#include "json_read.hpp"

#include <string>
#include <vector>

namespace daimodel {

struct Joint {
    std::string name;
    int         parent = -1;   /* always smaller than the joint's own index */
    V3          pos;           /* model space, bind pose */
    double      radius = 0.1;
};

struct Skeleton {
    std::vector<Joint> joints;
    int  find(const std::string &name) const;
    bool empty() const { return joints.empty(); }
};

bool is_left(const std::string &name);   /* ends in "_l" */

/* "wing_l" <-> "wing_r"; names without a side come back unchanged. */
std::string mirrored_name(const std::string &name);

/* Reads [{name,parent,pos,radius}]. Every "*_l" joint gets its "*_r" twin
 * mirrored across x = 0 unless the recipe defines one. */
bool read_skeleton(const Json &list, Skeleton &out, std::string *err);

} // namespace daimodel

#endif
