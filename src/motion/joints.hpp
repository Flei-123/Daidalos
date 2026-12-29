// The one biped skeleton every motion is stored in (docs/MOTION.md).
#ifndef DAI_MOTION_JOINTS_HPP
#define DAI_MOTION_JOINTS_HPP

#include <string>
#include <vector>

namespace daimotion {

struct HouseJoint {
    std::string name;
    int         parent = -1;   /* index into house_joints(), parents come first */
    int         mirror = -1;   /* the twin on the other side, itself for the middle */
};

/* Ids are stored in library files: only ever append. */
const std::vector<HouseJoint> &house_joints();
int house_index(const std::string &name);   /* -1 when it is not a house joint */

} // namespace daimotion

#endif
