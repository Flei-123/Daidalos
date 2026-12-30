#include "rig.hpp"

namespace daifigure {
namespace {

using daimath::conjugate;
using daimath::qmul;
using daimath::rotate;

// Sets the rotation a node has in model space.
void turn_to(const Skeleton &s, Pose *pose, int node, dai_quat global) {
    const int parent = s.parents[node];
    if (parent >= 0) global = qmul(conjugate(placed(s, *pose, parent).rotation), global);
    pose->set_rotation(node, global);
}

// Turns a node so that the point `child` of it lands in the direction of `goal`.
void aim(const Skeleton &s, Pose *pose, int node, int child, dai_vec3 goal) {
    const Placed at = placed(s, *pose, node);
    const dai_vec3 now = sub(placed(s, *pose, child).position, at.position);
    turn_to(s, pose, node, qmul(turn_from_to(now, sub(goal, at.position)), at.rotation));
}

}  // namespace

int Skeleton::find(const std::string &name) const {
    for (size_t i = 0; i < names.size(); ++i)
        if (names[i] == name) return (int)i;
    return -1;
}

dai_vec3 Pose::position(int n) const { return { trs[n * 10], trs[n * 10 + 1], trs[n * 10 + 2] }; }
void Pose::set_position(int n, dai_vec3 p) {
    trs[n * 10] = p.x;
    trs[n * 10 + 1] = p.y;
    trs[n * 10 + 2] = p.z;
}
dai_quat Pose::rotation(int n) const { return { trs[n * 10 + 3], trs[n * 10 + 4], trs[n * 10 + 5], trs[n * 10 + 6] }; }
void Pose::set_rotation(int n, dai_quat q) {
    trs[n * 10 + 3] = q.x;
    trs[n * 10 + 4] = q.y;
    trs[n * 10 + 5] = q.z;
    trs[n * 10 + 6] = q.w;
}

Placed placed(const Skeleton &s, const Pose &pose, int node) {
    const int parent = s.parents[node];
    if (parent < 0) return { pose.position(node), pose.rotation(node), pose.trs[(size_t)node * 10 + 7] };
    const Placed up = placed(s, pose, parent);
    return { add(up.position, rotate(up.rotation, scaled(pose.position(node), up.scale))),
             qmul(up.rotation, pose.rotation(node)), up.scale * pose.trs[(size_t)node * 10 + 7] };
}

void turn_end(const Skeleton &s, Pose *pose, int end, dai_quat wanted) {
    const dai_quat parent = placed(s, *pose, s.parents[(size_t)end]).rotation;
    pose->set_rotation(end, daimath::qmul(daimath::conjugate(parent), wanted));
}

void reach(const Skeleton &s, Pose *pose, int root, int mid, int end, dai_vec3 target, dai_vec3 bend) {
    const dai_vec3 a = placed(s, *pose, root).position, b = placed(s, *pose, mid).position,
                   c = placed(s, *pose, end).position;
    const float upper = length(sub(b, a)), lower = length(sub(c, b));
    if (upper < 1e-5f || lower < 1e-5f) return;
    const float far = std::max(std::fabs(upper - lower) + 1e-4f, std::min(length(sub(target, a)), upper + lower - 1e-4f));
    const dai_vec3 along = unit(sub(target, a), { 0, -1, 0 });
    const dai_vec3 side = unit(sub(bend, scaled(along, dot(bend, along))), { 1, 0, 0 });
    // Law of cosines: the angle at the root between the target and the first bone.
    const float cos_a = std::max(-1.0f, std::min(1.0f, (upper * upper + far * far - lower * lower) / (2 * upper * far)));
    const dai_vec3 knee = add(a, add(scaled(along, upper * cos_a), scaled(side, upper * std::sqrt(1 - cos_a * cos_a))));
    aim(s, pose, root, mid, knee);
    aim(s, pose, mid, end, add(a, scaled(along, far)));
}

void settle(const Skeleton &s, Pose *pose, const std::vector<Reach> &legs, float most) {
    float drop = 0;
    int top = -1;
    for (const Reach &leg : legs) {
        const dai_vec3 a = placed(s, *pose, leg.root).position, b = placed(s, *pose, leg.mid).position,
                       c = placed(s, *pose, leg.end).position;
        // Just short of straight, so the knee keeps its side.
        const float longest = 0.999f * (length(sub(b, a)) + length(sub(c, b)));
        const float flat = std::hypot(leg.target.x - a.x, leg.target.z - a.z);
        if (flat >= longest) continue;          // no height would help
        drop = std::max(drop, a.y - leg.target.y - std::sqrt(longest * longest - flat * flat));
        for (top = leg.root; s.parents[top] >= 0; top = s.parents[top]) {}
    }
    if (top < 0) return;
    dai_vec3 p = pose->position(top);
    p.y -= std::min(drop, most);
    pose->set_position(top, p);
}

void look(const Skeleton &s, Pose *pose, int head, dai_vec3 target, dai_vec3 forward, float limit) {
    const Placed at = placed(s, *pose, head);
    const dai_vec3 wanted = unit(sub(target, at.position), forward);
    dai_quat turn = turn_from_to(forward, wanted);
    const float angle = 2 * std::acos(std::min(1.0f, std::fabs(turn.w)));
    if (angle > limit) {
        const dai_vec3 axis = unit({ turn.x, turn.y, turn.z });
        const float sign = turn.w < 0 ? -1.0f : 1.0f, half = std::sin(limit / 2) * sign;
        turn = { axis.x * half, axis.y * half, axis.z * half, std::cos(limit / 2) * sign };
    }
    turn_to(s, pose, head, qmul(turn, at.rotation));
}

void layer(const Skeleton &s, Pose *pose, const Pose &other, int from) {
    for (size_t i = 0; i < s.parents.size(); ++i) {
        int up = (int)i;
        while (up >= 0 && up != from) up = s.parents[up];
        if (up != from) continue;
        std::copy(other.trs.begin() + i * 10, other.trs.begin() + i * 10 + 10, pose->trs.begin() + i * 10);
    }
}

}  // namespace daifigure
