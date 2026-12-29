// One motion's upper body on another's legs.
#include "joints.hpp"
#include "motion.hpp"

#include <algorithm>

namespace daimotion {

namespace {

bool above_the_hips(int joint) {
    const int spine = house_index("spine");
    for (; joint >= 0; joint = house_joints()[joint].parent)
        if (joint == spine) return true;
    return false;
}

struct From { const Motion *motion; size_t column; };

} // namespace

Motion combine(const Motion &legs, const Motion &upper) {
    std::vector<From> columns;
    Motion out = legs;
    out.joints.clear();
    const auto take = [&](const Motion &m, bool top) {
        for (size_t j = 0; j < m.joints.size(); ++j)
            if (above_the_hips(m.joints[j]) == top) {
                out.joints.push_back(m.joints[j]);
                columns.push_back({ &m, j });
            }
    };
    take(legs, false);
    take(upper, true);
    out.rot.assign(out.frames() * columns.size(), Quat{});
    const size_t period = upper.loop && upper.frames() > 1 ? upper.frames() - 1 : 0;
    for (size_t i = 0; i < out.frames(); ++i)
        for (size_t c = 0; c < columns.size(); ++c) {
            const Motion &m = *columns[c].motion;
            const size_t frame = &m == &legs ? i : period ? i % period : std::min(i, m.frames() - 1);
            out.at(i, c) = m.at(frame, columns[c].column);
        }
    /* an upper body that does not come round with the legs leaves a jump at the seam */
    if (out.loop) close_loop(out);
    return out;
}

} // namespace daimotion
