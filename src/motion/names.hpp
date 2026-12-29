// Translates the joint names of foreign skeletons into house joints.
#ifndef DAI_MOTION_NAMES_HPP
#define DAI_MOTION_NAMES_HPP

#include <string>
#include <vector>

namespace daimotion {

struct NameMap {
    std::vector<int> node_of;          /* per house joint the source node, -1 = none */
    std::vector<std::string> unused;   /* source names that mean no house joint */
};

/* Knows Mixamo, VRM, SOMA 77, UE/Quaternius, MakeHuman, common BVH names and the
 * house names. `parents` of the source, needed to order spine chains. */
NameMap map_names(const std::vector<std::string> &names, const std::vector<int> &parents);

/* Required house joints the map lacks, "" when it is complete. */
std::string missing_joints(const NameMap &map);

} // namespace daimotion

#endif
