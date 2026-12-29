#include "check.hpp"

#include "joints.hpp"

#include <algorithm>

namespace daimotion {

namespace {

const double kDegrees = 180 / kPi;

/* How far a joint misses the turn it was about to make. */
double jitter(const Motion &m, size_t joint) {
    double worst = 0;
    for (size_t i = 1; i + 1 < m.frames(); ++i) {
        const Quat expected = m.at(i, joint) * conj(m.at(i - 1, joint)) * m.at(i, joint);
        worst = std::max(worst, angle_between(normalised(expected), m.at(i + 1, joint)));
    }
    return worst * kDegrees;
}

/* In the T pose frame a knee folds by a positive turn about X. */
double knee_back(const Motion &m, size_t joint) {
    double worst = 0;
    for (size_t i = 0; i < m.frames(); ++i) {
        const V3 shin = rotate(m.at(i, joint), v3(0, -1, 0));
        worst = std::max(worst, std::atan2(shin.z, -shin.y));
    }
    return worst * kDegrees;
}

} // namespace

Check check_motion(const Motion &m) {
    Check out;
    out.glide = m.glide;
    for (size_t j = 0; j < m.joints.size(); ++j) {
        const std::string &name = house_joints()[m.joints[j]].name;
        /* Fingers flick fast without anyone seeing it. */
        const bool finger = name.find_first_of("123") != std::string::npos;
        if (!finger) out.jitter_deg = std::max(out.jitter_deg, jitter(m, j));
        if (name.compare(0, 4, "knee") == 0) out.knee_back_deg = std::max(out.knee_back_deg, knee_back(m, j));
    }
    return out;
}

} // namespace daimotion
