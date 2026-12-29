// Mirroring, cutting and closing loops.
#include "joints.hpp"
#include "motion.hpp"

#include <algorithm>

namespace daimotion {

namespace {

const int kSeamFrames = 5, kSeamPasses = 3;
/* A loop window keeps this share of the clip and of its liveliness: the ends
 * that match best are otherwise found where the performer stands still. */
const double kLeastShare = 0.35, kLeastActivity = 0.85;
/* Hip heights: a loop cut out of a climb is left this far up at most. */
const double kHighestLoop = 1.2;

Quat mirrored(const Quat &q) { return { q.x, -q.y, -q.z, q.w }; }

double gap(const Motion &m, size_t a, size_t b) {
    double sum = 0;
    for (size_t j = 0; j < m.joints.size(); ++j) sum += angle_between(m.at(a, j), m.at(b, j));
    return sum / (m.joints.empty() ? 1 : m.joints.size()) + std::fabs(m.hips[a].y - m.hips[b].y);
}

void keep(Motion &m, size_t first, size_t last) {
    const size_t n = m.joints.size();
    m.rot.assign(m.rot.begin() + first * n, m.rot.begin() + (last + 1) * n);
    m.hips.assign(m.hips.begin() + first, m.hips.begin() + last + 1);
    m.contacts.assign(m.contacts.begin() + first, m.contacts.begin() + last + 1);
    const V3 start = m.hips.front();
    for (V3 &h : m.hips) h = v3(h.x - start.x, h.y, h.z - start.z);
}

/* Matching the two end poses leaves a kink in the speed of joints at the seam,
 * which shows as a twitch once per round. The frames around it are averaged
 * with their neighbours, fully at the seam and fading out. */
void soften_seam(Motion &m) {
    const int period = static_cast<int>(m.frames()) - 1;
    if (period < 4 * kSeamFrames) return;
    const auto wrap = [period](int i) { return static_cast<size_t>((i + period) % period); };
    for (int pass = 0; pass < kSeamPasses; ++pass) {
        const Motion before = m;
        for (int d = -kSeamFrames + 1; d < kSeamFrames; ++d) {
            const size_t i = wrap(d), a = wrap(d - 1), b = wrap(d + 1);
            const double w = 1 - std::abs(d) / static_cast<double>(kSeamFrames);
            for (size_t j = 0; j < m.joints.size(); ++j) {
                const Quat around = normalised(nlerp(before.at(a, j), before.at(b, j), 0.5));
                m.at(i, j) = normalised(nlerp(before.at(i, j), around, w * 0.5));
            }
            const V3 mid = mul(add(before.hips[a], before.hips[b]), 0.5);
            m.hips[i] = add(before.hips[i], mul(sub(mid, before.hips[i]), w * 0.5));
        }
    }
    for (size_t j = 0; j < m.joints.size(); ++j) m.at(period, j) = m.at(0, j);
    m.hips[period] = m.hips[0];
}

/* The film or the game places a climber; the loop itself starts near the floor. */
void lower_to_floor(Motion &m) {
    double lowest = m.hips.front().y;
    for (const V3 &h : m.hips) lowest = std::min(lowest, h.y);
    if (lowest <= kHighestLoop) return;
    for (V3 &h : m.hips) h.y -= lowest - 1;
}

} // namespace

void mirror(Motion &m) {
    for (int &j : m.joints) j = house_joints()[j].mirror;
    for (Quat &q : m.rot) q = mirrored(q);
    for (V3 &h : m.hips) h.x = -h.x;
    for (uint8_t &c : m.contacts)
        c = static_cast<uint8_t>(((c & kLeftDown) ? kRightDown : 0) | ((c & kRightDown) ? kLeftDown : 0));
    m.vx = -m.vx;
}

void cut(Motion &m, double from, double to) {
    if (m.frames() < 2) return;
    const double end = static_cast<double>(m.frames() - 1);
    const size_t first = static_cast<size_t>(std::max(0.0, std::min(end - 1, std::floor(from * kFps + 0.5))));
    const size_t last = static_cast<size_t>(std::max(first + 1.0, std::min(end, std::floor(to * kFps + 0.5))));
    keep(m, first, last);
    m.loop = false;
}

void close_loop(Motion &m) {
    const size_t n = m.frames();
    if (n < 2) return;
    for (size_t j = 0; j < m.joints.size(); ++j) {
        const Quat fix = m.at(0, j) * conj(m.at(n - 1, j));
        for (size_t i = 0; i < n; ++i)
            m.at(i, j) = normalised(nlerp(Quat{}, fix, static_cast<double>(i) / (n - 1)) * m.at(i, j));
    }
    const V3 drift = sub(m.hips.back(), m.hips.front());
    for (size_t i = 0; i < n; ++i) m.hips[i] = sub(m.hips[i], mul(drift, static_cast<double>(i) / (n - 1)));
    m.contacts.back() = m.contacts.front();
    soften_seam(m);
    m.loop = true;
}

void find_loop(Motion &m, double shortest_seconds) {
    const size_t n = m.frames(),
                 shortest = std::max(static_cast<size_t>(shortest_seconds * kFps), static_cast<size_t>(n * kLeastShare));
    if (n <= shortest + 1) return;
    size_t best_a = 0, best_b = n - 1;
    double best = 1e30;
    std::vector<double> moved(1, 0);
    for (size_t i = 0; i + 1 < n; ++i) moved.push_back(moved.back() + gap(m, i, i + 1));
    const double least = kLeastActivity * moved.back() / (n - 1);
    for (size_t a = 0; a + shortest < n; ++a)
        for (size_t b = a + shortest; b < n - 1; ++b) {
            if (moved[b] - moved[a] < least * (b - a)) continue;
            /* The next frames must agree too, else the two move in other directions. */
            const double d = gap(m, a, b) + gap(m, a + 1, b + 1);
            if (d < best) { best = d; best_a = a; best_b = b; }
        }
    const V3 travel = mul(sub(m.hips[best_b], m.hips[best_a]), kFps / (best_b - best_a));
    keep(m, best_a, best_b);
    for (size_t i = 0; i < m.frames(); ++i)
        m.hips[i] = sub(m.hips[i], v3(travel.x * i / kFps, 0, travel.z * i / kFps));
    m.vx += travel.x;
    m.vz += travel.z;
    close_loop(m);
    lower_to_floor(m);
}

} // namespace daimotion
