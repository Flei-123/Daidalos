// One moment of a computed walk: turns from rest per node, the positions that
// follow from them, and the track keys that store both.
#ifndef DAI_MOTION_QUADRUPED_POSTURE_HPP
#define DAI_MOTION_QUADRUPED_POSTURE_HPP

#include "retarget.hpp"

#include <string>
#include <vector>

namespace daimotion {

/* By name: the paw at the end of a leg is no house joint. -1 when missing. */
int node_named(const Rig &rig, const std::string &name);

class Posture {
  public:
    explicit Posture(const Rig &rig);

    /* `turn` is in model space and measured from rest, whatever the parents do. */
    void turn(int node, const Quat &turn);
    void shift(int node, V3 by);
    /* Brings the positions up to date; untouched nodes follow their parent. */
    void resolve();

    V3 position(int node) const { return pos_[node]; }
    void key_rotation(int node, double time, NodeTrack &track) const;
    void key_translation(int node, double time, NodeTrack &track) const;

  private:
    Quat world_rotation(int node) const;

    const Rig        &rig_;
    std::vector<Quat> turns_;
    std::vector<bool> turned_;
    std::vector<V3>   shifts_, pos_;
};

} // namespace daimotion

#endif
