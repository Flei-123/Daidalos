// The body over the four legs of a walk, read from the same footfall phases as
// the legs. Tails get no track: they swing by themselves (docs/MOTION.md).
#ifndef DAI_MOTION_QUADRUPED_TRUNK_HPP
#define DAI_MOTION_QUADRUPED_TRUNK_HPP

#include "quadruped_posture.hpp"

namespace daimotion {

/* When the left feet touch down, as shares of the cycle; the right ones follow
 * half a cycle later. */
struct Footfall {
    double hind_left = 0.0, fore_left = 0.25;
    double duty = 0.65;          /* share of the cycle a foot stands */
};

class Trunk {
  public:
    Trunk(const Rig &rig, V3 forward, double leg_length, const Footfall &steps);

    /* Turns and shifts of trunk, neck, head and shoulder girdle at `u` cycles,
     * the whole body lowered by `drop`. */
    void pose(double u, double drop, Posture &posture) const;
    /* The nodes pose() turns, and those it moves. */
    const std::vector<int> &turned() const { return turned_; }
    const std::vector<int> &moved() const { return moved_; }

  private:
    void pose_back(double u, double drop, Posture &posture) const;
    void pose_head(double u, Posture &posture) const;
    void pose_shoulders(double u, Posture &posture) const;
    Quat girdle(double u, double foot, double yaw, double roll, double pitch) const;

    V3       forward_, side_;
    double   leg_, span_;
    Footfall steps_;
    int      hips_, spine_, chest_, upper_chest_, neck_, head_, shoulder_[2];
    std::vector<int> turned_, moved_;
};

} // namespace daimotion

#endif
