// The bones of a person under the engine's own joint names, and the pose every
// figure is bound in.
#ifndef DAI_HUMAN_RIG_HPP
#define DAI_HUMAN_RIG_HPP

#include "motion.hpp"
#include "pack.hpp"

#include "../modelling/skeleton.hpp"

namespace daihuman {

/* What holds one point: published bones, by their place in Rig::bones. */
struct Grip { std::vector<std::pair<uint16_t, float>> bones; };

struct Rig {
    daimodel::Skeleton skeleton;               /* house joints, in the rest pose */
    std::vector<std::string> bones;            /* published names */
    std::vector<V3>     published;             /* where the joints are before that pose */
    std::vector<Motion> rest;                  /* per published bone: from the published pose to ours */
    std::vector<Grip>   grips;                 /* per point of the body */

    /* `at` is a point of the published pose held by `grip`. */
    Motion motion(const Grip &grip) const;
    daimodel::Weights weights(const Grip &grip) const;   /* four house joints at most */

    std::vector<std::vector<std::pair<uint8_t, float>>> house;   /* per published bone: joints and shares */
};

/* What holds a point between three others. */
Grip mixed(const std::array<const Grip *, 3> &of, const std::array<float, 3> &share);

/* `points` is the shaped body, still in the published pose. */
bool make_rig(const Pack &pack, const std::vector<V3> &points, Rig *out, std::string *err);

} // namespace daihuman

#endif
