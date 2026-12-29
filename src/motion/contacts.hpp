// When a foot is planted, and how fast an on-the-spot walk would travel.
#ifndef DAI_MOTION_CONTACTS_HPP
#define DAI_MOTION_CONTACTS_HPP

#include "motion.hpp"

namespace daimotion {

/* Fills `m.contacts`. `feet` holds per frame the left and right sole point in hip
 * heights, travel included. Returns the velocity (x, z) the figure has to move
 * with for its planted feet to stand still: non-zero only for clips made on the
 * spot. */
V3 find_contacts(const std::vector<std::pair<V3, V3>> &feet, V3 travel_per_second, Motion &m);

} // namespace daimotion

#endif
