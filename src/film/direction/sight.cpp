#include "sight.hpp"

#include "vec.hpp"

#include <algorithm>

namespace daifilm {
namespace direction {
namespace {

const float CLEARANCE = 0.15f;      // metres the camera keeps from anything
const float SHORT_OF_END = 0.97f;   // the subject's own surroundings are not in front of it
const int GROUND_STEPS = 24;

dai_vec3 to_local(const daigame::NodeBox &box, dai_vec3 p) {
    const dai_quat back{ -box.rotation.x, -box.rotation.y, -box.rotation.z, box.rotation.w };
    return rotate_by(back, p - box.centre);
}

bool inside(const daigame::NodeBox &box, dai_vec3 p, float margin) {
    const dai_vec3 l = to_local(box, p);
    return std::fabs(l.x) <= box.half.x + margin && std::fabs(l.y) <= box.half.y + margin &&
           std::fabs(l.z) <= box.half.z + margin;
}

// Slab test; *enter is the part of the way at which the segment goes in.
bool hits(const daigame::NodeBox &box, dai_vec3 from, dai_vec3 to, float *enter) {
    const dai_vec3 a = to_local(box, from), d = to_local(box, to) - a;
    const float start[3] = { a.x, a.y, a.z }, way[3] = { d.x, d.y, d.z };
    const float half[3] = { box.half.x, box.half.y, box.half.z };
    float low = 0, high = 1;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(way[i]) < 1e-6f) {
            if (std::fabs(start[i]) > half[i]) return false;
            continue;
        }
        float one = (-half[i] - start[i]) / way[i], two = (half[i] - start[i]) / way[i];
        if (one > two) std::swap(one, two);
        low = std::max(low, one);
        high = std::min(high, two);
        if (low > high) return false;
    }
    *enter = low;
    return true;
}

}  // namespace

bool Obstacles::under(dai_vec3 p, const char **which) const {
    *which = below_ ? below_(p) : nullptr;
    return *which != nullptr;
}

std::string Obstacles::blocks(dai_vec3 from, dai_vec3 to, float *at) const {
    std::string name;
    float first = SHORT_OF_END, enter = 0;
    for (const Block &b : blocks_)
        if (hits(b.box, from, to, &enter) && enter < first) {
            first = enter;
            name = b.name;
        }
    for (int i = 0; i < GROUND_STEPS; ++i) {
        const float part = i / (float)GROUND_STEPS;
        const char *surface = nullptr;
        if (part < first && under(from + (to - from) * part, &surface)) {
            first = part;
            name = surface;
        }
    }
    if (at) *at = name.empty() ? 1.0f : first;
    return name;
}

std::string Obstacles::holds(dai_vec3 eye) const {
    const char *surface = nullptr;
    if (under(eye - dai_vec3{ 0, CLEARANCE, 0 }, &surface)) return surface;
    for (const Block &b : blocks_)
        if (inside(b.box, eye, CLEARANCE)) return b.name;
    return "";
}

float Obstacles::seen(dai_vec3 eye, const std::vector<dai_vec3> &points, std::string *by) const {
    if (points.empty()) return 1;
    int free = 0;
    for (const dai_vec3 &p : points) {
        const std::string hit = blocks(eye, p);
        if (hit.empty()) ++free;
        else if (by) *by = hit;
    }
    return free / (float)points.size();
}

}  // namespace direction
}  // namespace daifilm
