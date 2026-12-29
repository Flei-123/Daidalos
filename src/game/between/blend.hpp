// The world between two of its ticks. A game moves in ticks; a film takes several
// frames for one picture, and in slow motion several pictures within one tick.
#ifndef DAI_GAME_BETWEEN_BLEND_HPP
#define DAI_GAME_BETWEEN_BLEND_HPP

#include "dai_render.h"

#include <cstdint>
#include <vector>

namespace daibetween {

// Everything drawn at one tick.
struct Drawn {
    std::vector<dai_render_instance> things;
    std::vector<uint32_t> owners;       // whose each thing is; those of one owner stand in a row
    std::vector<float> joints;          // 4x4 each, for joint_offset of the things
    std::vector<float> faces;           // weights of shapes, for face of the things
};

struct Pose {
    dai_vec3 position{ 0, 0, 0 };
    dai_quat rotation{ 0, 0, 0, 1 };
};

// `alpha` 0 is `before`, 1 is `after`. What is somewhere else altogether a tick later has
// jumped: it stays where it is until half way instead of being dragged through the picture.
Pose blend(const Pose &before, const Pose &after, float alpha);
// The same for everything drawn; what only one of the two has shows for its half.
void blend(const Drawn &before, const Drawn &after, float alpha, Drawn *out);

// Where the `things`, one for each of `owners`, were in `last`: in the same order, for
// dai_render_motion(). What was not there, or somewhere else altogether, has not moved.
// The joints and weights of then lie behind those of now; null = there is no room for them,
// and a figure moves in the pose it has.
struct Behind { uint32_t joints, faces; };
std::vector<dai_render_instance> earlier(const Drawn &last, const dai_render_instance *things,
                                         const std::vector<uint32_t> &owners, const Behind *now);

}  // namespace daibetween

#endif
