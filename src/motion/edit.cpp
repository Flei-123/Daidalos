// Mirroring, cutting and closing loops.
#include "joints.hpp"
#include "motion.hpp"

#include <algorithm>

namespace daimotion {

namespace {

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
    m.loop = true;
}

void find_loop(Motion &m, double shortest_seconds) {
    const size_t n = m.frames(), shortest = static_cast<size_t>(shortest_seconds * kFps);
    if (n <= shortest + 1) return;
    size_t best_a = 0, best_b = n - 1;
    double best = 1e30;
    for (size_t a = 0; a + shortest < n; ++a)
        for (size_t b = a + shortest; b < n - 1; ++b) {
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
}

} // namespace daimotion
