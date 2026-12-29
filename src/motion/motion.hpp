// A stored motion, independent of any figure (docs/MOTION.md).
#ifndef DAI_MOTION_MOTION_HPP
#define DAI_MOTION_MOTION_HPP

#include "source.hpp"

#include <cstdint>

namespace daimotion {

const uint8_t kLeftDown = 1, kRightDown = 2;

struct Motion {
    std::string name;
    bool        loop = false;        /* the last frame equals the first */
    double      vx = 0, vz = 0;      /* travel of a loop, hip heights per second */
    std::vector<int> joints;         /* house joints that carry rotations */
    /* frames x joints, rotations relative to the T pose, parent after parent,
     * about the model's axes */
    std::vector<Quat>    rot;
    std::vector<V3>      hips;       /* per frame, hip heights; y = 1 stands */
    std::vector<uint8_t> contacts;   /* per frame, which feet are planted */
    double glide = 0;                /* import check, not stored (check.hpp) */

    size_t frames() const { return hips.size(); }
    double duration() const { return frames() > 1 ? (frames() - 1) / kFps : 0; }
    double speed() const { return std::sqrt(vx * vx + vz * vz); }
    Quat  &at(size_t frame, size_t joint) { return rot[frame * joints.size() + joint]; }
    const Quat &at(size_t frame, size_t joint) const { return rot[frame * joints.size() + joint]; }
};

enum class Loop { AUTO, YES, NO };

/* Translates one foreign motion into the house skeleton, finds the foot
 * contacts, takes the travel of a loop out as a velocity and closes the loop. */
bool convert(const Source &source, Loop loop, Motion &out, std::string *err);

/* Legs, hips and travel of `legs`, everything from the spine up of `upper`. A
 * shorter upper motion starts again (a loop) or holds its last pose. */
Motion combine(const Motion &legs, const Motion &upper);
void mirror(Motion &m);
/* Keeps [from, to] seconds; the result is not a loop any more. */
void cut(Motion &m, double from, double to);
/* Spreads the gap between last and first frame over the whole motion. */
void close_loop(Motion &m);
/* Cuts to the window whose two ends look most alike, then closes it. */
void find_loop(Motion &m, double shortest_seconds);

} // namespace daimotion

#endif
