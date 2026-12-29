// A figure being posed: the shared ground of retargeting and its corrections.
#ifndef DAI_MOTION_BODY_HPP
#define DAI_MOTION_BODY_HPP

#include "motion.hpp"

namespace daimotion {

struct Body {
    const Rig *rig = nullptr;
    double     floor = 0, hip = 1;   /* floor height of the rest pose, hip height above it */

    /* Turns node `n` and everything below it around the node. */
    void turn(Pose &pose, int n, const Quat &q) const;
    bool below(int node, int ancestor) const;
};

/* Plants the feet where `contacts` says so and keeps the soles out of the floor.
 * `poses` include the travel. */
void plant_feet(const Body &body, const std::vector<uint8_t> &contacts, std::vector<Pose> &poses);

/* Swings arms out that would pass through the trunk. */
void clear_arms(const Body &body, std::vector<Pose> &poses);

/* Lowest sole point of one foot ("_l"/"_r"); `toe` receives which one it was. */
V3 sole_point(const Body &body, const Pose &pose, const std::string &side, bool *toe = nullptr);
/* The heel (toe = false) or ball of the foot, on the sole. */
V3 sole_of(const Body &body, const Pose &pose, const std::string &side, bool toe);

} // namespace daimotion

#endif
