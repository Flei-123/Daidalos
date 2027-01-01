// The foot locks of one figure: fed once a tick, laid on the pose of every picture.
#ifndef DAI_GAME_WALK_LOCK_FEET_HPP
#define DAI_GAME_WALK_LOCK_FEET_HPP

#include "clip_walk.hpp"

namespace daigame {

struct LockFrame {
    const ClipGait &gait;
    const Stand &stand;
    float clip_share;                   // 0..1 into the clip, for its contacts
    float pace;                         // clip lengths per second, negative when walking backwards
};

// Reads the slope under the figure from how its node climbs.
void follow_slope(ClipWalk *w, dai_vec3 moved, float dt);
// `trs` is the pose before the locks.
void feed_locks(ClipWalk *w, const LockFrame &frame, const std::vector<float> &trs, dai_model *model,
                dai_vec3 moved, bool carried, float dt);
void release_locks(ClipWalk *w);
// The shifts in model units for this picture; false when no foot is off its clip.
bool lock_offsets(const ClipWalk &w, const ClipGait &gait, const Stand &stand, const daifigure::Skeleton &skeleton,
                  const daifigure::Pose &pose, std::vector<daifigure::FootShift> *out);

}  // namespace daigame

#endif
