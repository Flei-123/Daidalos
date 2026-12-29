// Finding box meshes and joining their instances.
#include "solid_box.hpp"
#include "quat.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace daicull {
namespace {

const uint32_t MOST_INDICES = 3 * 768;      // a box, even a finely cut one
const float FLAT = 1e-4f;                   // metres: on a face
const float SAME = 1e-3f;                   // metres: joins
const float AREA_SLACK = 1e-3f;             // share of the face

}  // namespace

bool is_solid_box(const float *positions, size_t stride, uint32_t vertex_count, const uint32_t *indices,
                  uint32_t index_count, dai_vec3 *lo, dai_vec3 *hi) {
    if (!vertex_count || index_count < 36 || index_count > MOST_INDICES) return false;
    const auto at = [&](uint32_t i) {
        const float *p = reinterpret_cast<const float *>(reinterpret_cast<const char *>(positions) + stride * i);
        return dai_vec3{ p[0], p[1], p[2] };
    };
    *lo = *hi = at(0);
    for (uint32_t i = 1; i < vertex_count; ++i)
        for (int a = 0; a < 3; ++a) {
            axis(*lo, a) = std::min(axis(*lo, a), axis(at(i), a));
            axis(*hi, a) = std::max(axis(*hi, a), axis(at(i), a));
        }
    for (int a = 0; a < 3; ++a)
        if (axis(*hi, a) - axis(*lo, a) < SAME) return false;
    float area[6] = {};
    for (uint32_t i = 0; i + 2 < index_count; i += 3) {
        if (std::max({ indices[i], indices[i + 1], indices[i + 2] }) >= vertex_count) return false;
        const dai_vec3 p = at(indices[i]), q = at(indices[i + 1]), r = at(indices[i + 2]);
        const dai_vec3 u{ q.x - p.x, q.y - p.y, q.z - p.z }, v{ r.x - p.x, r.y - p.y, r.z - p.z };
        const dai_vec3 n{ u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x };
        const float twice = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
        if (twice < 1e-10f) continue;
        int face = -1;
        for (int a = 0; a < 3 && face < 0; ++a)
            for (int top = 0; top < 2 && face < 0; ++top) {
                const float plane = axis(top ? *hi : *lo, a);
                if (std::fabs(axis(p, a) - plane) < FLAT && std::fabs(axis(q, a) - plane) < FLAT &&
                    std::fabs(axis(r, a) - plane) < FLAT) face = a * 2 + top;
            }
        if (face < 0) return false;
        area[face] += twice * 0.5f;
    }
    for (int f = 0; f < 6; ++f) {
        const int a = f / 2, b = (a + 1) % 3, c = (a + 2) % 3;
        const float whole = (axis(*hi, b) - axis(*lo, b)) * (axis(*hi, c) - axis(*lo, c));
        if (std::fabs(area[f] - whole) > whole * AREA_SLACK) return false;
    }
    return true;
}

namespace {

bool same_turn(const Box &a, const Box &b) {
    return std::fabs(a.turn.x - b.turn.x) + std::fabs(a.turn.y - b.turn.y) + std::fabs(a.turn.z - b.turn.z) +
           std::fabs(a.turn.w - b.turn.w) < 1e-4f;
}

// Joins along axis `a` what agrees on the two others. The sort keys are made
// once per box: rounding inside the comparison cost more than the sort.
void join_along(std::vector<Box> *boxes, int a) {
    const int b = (a + 1) % 3, c = (a + 2) % 3;
    using Key = std::tuple<long, long, long, long, long, long, long, long, float>;
    std::vector<std::pair<Key, Box>> sorted;
    sorted.reserve(boxes->size());
    for (const Box &x : *boxes) {
        const auto q = [](float v) { return std::lround(v / SAME); };
        sorted.push_back({ Key(std::lround(x.turn.x * 1e4f), std::lround(x.turn.y * 1e4f),
                               std::lround(x.turn.z * 1e4f), std::lround(x.turn.w * 1e4f),
                               q(axis(x.lo, b)), q(axis(x.hi, b)), q(axis(x.lo, c)), q(axis(x.hi, c)),
                               axis(x.lo, a)), x });
    }
    std::sort(sorted.begin(), sorted.end(), [](const auto &x, const auto &y) { return x.first < y.first; });
    for (size_t i = 0; i < sorted.size(); ++i) (*boxes)[i] = sorted[i].second;
    size_t kept = 0;
    for (size_t i = 0; i < boxes->size(); ++i) {
        const Box next = (*boxes)[i];
        if (kept) {
            Box &last = (*boxes)[kept - 1];
            const bool agrees = same_turn(last, next) && std::fabs(axis(last.lo, b) - axis(next.lo, b)) < SAME &&
                                std::fabs(axis(last.hi, b) - axis(next.hi, b)) < SAME &&
                                std::fabs(axis(last.lo, c) - axis(next.lo, c)) < SAME &&
                                std::fabs(axis(last.hi, c) - axis(next.hi, c)) < SAME;
            if (agrees && axis(next.lo, a) <= axis(last.hi, a) + SAME) {
                axis(last.hi, a) = std::max(axis(last.hi, a), axis(next.hi, a));
                continue;
            }
        }
        (*boxes)[kept++] = next;
    }
    boxes->resize(kept);
}

}  // namespace

void join_boxes(std::vector<Box> *boxes) {
    for (int a = 0; a < 3; ++a) join_along(boxes, a);
}

}  // namespace daicull
