#include "contacts.hpp"

#include <algorithm>

namespace daimotion {

namespace {

const double kLow = 0.07;          /* hip heights above the lowest the foot gets */
const double kStill = 0.3;         /* hip heights per second */
const double kTravels = 0.25;      /* less root travel than this counts as on the spot */
const double kWalkSpeed = 0.3;     /* a slower backward drift of low feet is shuffling */
const size_t kShortest = 3;        /* frames */

V3 flat(V3 v) { return v3(v.x, 0, v.z); }

V3 velocity(const std::vector<V3> &p, size_t i) {
    const size_t a = i ? i - 1 : 0, b = std::min(i + 1, p.size() - 1);
    return b > a ? mul(sub(p[b], p[a]), kFps / (b - a)) : v3(0, 0, 0);
}

double floor_of(const std::vector<V3> &foot) {
    double low = foot.empty() ? 0 : foot.front().y;
    for (const V3 &p : foot) low = std::min(low, p.y);
    return low;
}

/* The median ground velocity of the low foot, frame for frame the lower one. */
V3 drift_of_low_feet(const std::vector<V3> &left, const std::vector<V3> &right) {
    std::vector<double> x, z;
    const double low_l = floor_of(left) + kLow, low_r = floor_of(right) + kLow;
    for (size_t i = 0; i < left.size(); ++i) {
        const bool use_left = left[i].y <= right[i].y;
        const std::vector<V3> &foot = use_left ? left : right;
        if (foot[i].y > (use_left ? low_l : low_r)) continue;
        const V3 v = velocity(foot, i);
        x.push_back(v.x);
        z.push_back(v.z);
    }
    if (x.empty()) return v3(0, 0, 0);
    std::nth_element(x.begin(), x.begin() + x.size() / 2, x.end());
    std::nth_element(z.begin(), z.begin() + z.size() / 2, z.end());
    return v3(x[x.size() / 2], 0, z[z.size() / 2]);
}

void drop_short(std::vector<uint8_t> &contacts, uint8_t bit) {
    for (size_t i = 0; i < contacts.size();) {
        size_t end = i;
        while (end < contacts.size() && (contacts[end] & bit)) ++end;
        if (end > i && end - i < kShortest && i && end < contacts.size())
            for (size_t k = i; k < end; ++k) contacts[k] &= static_cast<uint8_t>(~bit);
        i = end > i ? end : i + 1;
    }
}

void mark(const std::vector<V3> &foot, V3 add_travel, uint8_t bit, std::vector<uint8_t> &contacts) {
    const double low = floor_of(foot) + kLow;
    for (size_t i = 0; i < foot.size(); ++i)
        if (foot[i].y <= low && length(flat(add(velocity(foot, i), add_travel))) < kStill) contacts[i] |= bit;
    drop_short(contacts, bit);
}

/* Share of frames in which the lower foot is on the floor, moving, unplanted. */
double gliding(const std::vector<V3> &left, const std::vector<V3> &right, V3 add_travel,
               const std::vector<uint8_t> &contacts) {
    const double low_l = floor_of(left) + kLow / 2, low_r = floor_of(right) + kLow / 2;
    size_t count = 0;
    for (size_t i = 0; i < left.size(); ++i) {
        const bool use_left = left[i].y <= right[i].y;
        const std::vector<V3> &foot = use_left ? left : right;
        if (contacts[i] || foot[i].y > (use_left ? low_l : low_r)) continue;
        if (length(flat(add(velocity(foot, i), add_travel))) > 2 * kStill) ++count;
    }
    return left.empty() ? 0 : static_cast<double>(count) / left.size();
}

} // namespace

V3 find_contacts(const std::vector<std::pair<V3, V3>> &feet, V3 travel_per_second, Motion &m) {
    std::vector<V3> left, right;
    for (const std::pair<V3, V3> &f : feet) {
        left.push_back(f.first);
        right.push_back(f.second);
    }
    V3 missing = v3(0, 0, 0);
    if (length(travel_per_second) < kTravels) {
        const V3 drift = drift_of_low_feet(left, right);
        if (length(drift) > kWalkSpeed) missing = mul(drift, -1);
    }
    m.contacts.assign(feet.size(), 0);
    mark(left, missing, kLeftDown, m.contacts);
    mark(right, missing, kRightDown, m.contacts);
    m.glide = gliding(left, right, missing, m.contacts);
    return missing;
}

} // namespace daimotion
