// What IK cannot repair in a captured or generated motion.
#ifndef DAI_MOTION_CHECK_HPP
#define DAI_MOTION_CHECK_HPP

#include "motion.hpp"

namespace daimotion {

struct Check {
    double jitter_deg = 0;      /* hardest sudden change of any joint's turn */
    double knee_back_deg = 0;   /* furthest a knee bends the wrong way */
    double glide = 0;           /* share of the time a low foot moves without being planted */
};

Check check_motion(const Motion &m);

} // namespace daimotion

#endif
