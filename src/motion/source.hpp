// A motion as a foreign file holds it: its own skeleton and every moment posed.
#ifndef DAI_MOTION_SOURCE_HPP
#define DAI_MOTION_SOURCE_HPP

#include "rig.hpp"

#include <string>
#include <vector>

namespace daimotion {

const double kFps = 30;   /* every stored motion */

struct Source {
    std::string       name;
    Rig               rig;
    std::vector<Pose> frames;   /* at kFps */
};

/* Reads a .bvh (one motion) or a .glb (all its animations, or only `only`). */
bool read_sources(const std::string &path, const std::string &only, std::vector<Source> &out, std::string *err);

bool read_bvh(const std::string &path, Source &out, std::string *err);

/* World pose from local transforms, parents first. */
Pose world_pose(const Rig &rig, const std::vector<V3> &local_pos, const std::vector<Quat> &local_rot);

} // namespace daimotion

#endif
