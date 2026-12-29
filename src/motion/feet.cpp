// Foot planting: where a planted sole has to stay, and the two bone leg solve
// that gets it there.
#include "body.hpp"

#include <algorithm>

namespace daimotion {

namespace {

const double kStraightest = 0.999;   /* of the leg length: a knee never locks */
/* The hips come down before a leg is this long: a nearly straight knee jumps at
 * the smallest move of the foot. */
const double kEasy = 0.985;
const int kSmooth = 3;               /* frames to either side */

struct Leg { int thigh, knee, ankle; };

Leg leg_of(const Body &b, const std::string &s) {
    return { b.rig->node(("thigh" + s).c_str()), b.rig->node(("knee" + s).c_str()), b.rig->node(("ankle" + s).c_str()) };
}

/* Per frame how far the ankle has to move so the sole stands still. */
std::vector<V3> planted_offsets(const Body &body, const std::vector<uint8_t> &contacts, uint8_t bit,
                                const std::string &s, const std::vector<Pose> &poses) {
    std::vector<V3> out(poses.size(), v3(0, 0, 0));
    std::vector<bool> down(poses.size(), false);
    V3 anchor = v3(0, 0, 0);
    bool on_toe = false;
    for (size_t i = 0; i < poses.size(); ++i) {
        if (!(contacts[i] & bit)) continue;
        bool toe = false;
        V3 point = sole_point(body, poses[i], s, &toe);
        if (!i || !down[i - 1]) {
            anchor = point;
        } else if (toe != on_toe) {
            /* The foot rolls: the new point inherits the old one's correction. */
            anchor = add(anchor, sub(point, sole_of(body, poses[i], s, on_toe)));
        }
        anchor.y = body.floor;
        on_toe = toe;
        down[i] = true;
        out[i] = sub(anchor, point);
    }
    /* In the air: from the offset the foot left with to the one it lands with. */
    for (size_t i = 0; i < poses.size();) {
        if (down[i]) { ++i; continue; }
        size_t end = i;
        while (end < poses.size() && !down[end]) ++end;
        const V3 from = i ? out[i - 1] : end < poses.size() ? out[end] : v3(0, 0, 0);
        const V3 to = end < poses.size() ? out[end] : from;
        for (size_t k = i; k < end; ++k)
            out[k] = lerp(from, to, smooth_step(double(k - i + 1) / (end - i + 1)));
        i = end;
    }
    for (size_t i = 0; i < poses.size(); ++i) {
        const double low = sole_point(body, poses[i], s).y + out[i].y;
        if (low < body.floor) out[i].y += body.floor - low;
    }
    return out;
}

/* How far the hips have to come down so both planted feet can be reached. */
std::vector<double> hip_drops(const Body &body, const std::vector<Pose> &poses, const std::vector<V3> *targets) {
    std::vector<double> need(poses.size(), 0), out(poses.size(), 0);
    for (int side = 0; side < 2; ++side) {
        const Leg leg = leg_of(body, side ? "_r" : "_l");
        const std::vector<RigNode> &n = body.rig->nodes;
        const double reach = kEasy * (length(sub(n[leg.knee].pos, n[leg.thigh].pos)) +
                                             length(sub(n[leg.ankle].pos, n[leg.knee].pos)));
        for (size_t i = 0; i < poses.size(); ++i) {
            const V3 d = sub(poses[i].pos[leg.thigh], targets[side][i]);
            const double flat = std::sqrt(d.x * d.x + d.z * d.z);
            if (length(d) > reach && flat < reach) need[i] = std::max(need[i], d.y - std::sqrt(reach * reach - flat * flat));
        }
    }
    /* The widest neighbour first, then the mean: smooth and never too little. */
    std::vector<double> wide(need);
    const int count = static_cast<int>(need.size());
    for (int i = 0; i < count; ++i)
        for (int k = std::max(0, i - kSmooth); k <= std::min(count - 1, i + kSmooth); ++k)
            wide[i] = std::max(wide[i], need[k]);
    for (int i = 0; i < count; ++i) {
        int used = 0;
        for (int k = std::max(0, i - kSmooth); k <= std::min(count - 1, i + kSmooth); ++k, ++used) out[i] += wide[k];
        out[i] /= used;
    }
    return out;
}

void solve_leg(const Body &body, const Leg &leg, V3 target, Pose &pose) {
    const V3 a = pose.pos[leg.thigh], b = pose.pos[leg.knee], c = pose.pos[leg.ankle];
    const Quat foot = pose.rot[leg.ankle];
    const double upper = length(sub(b, a)), lower = length(sub(c, b));
    const double dist = std::max(std::fabs(upper - lower) + 1e-4,
                                 std::min(length(sub(target, a)), (upper + lower) * kStraightest));
    const double now = std::acos(std::max(-1.0, std::min(1.0, dot(normalise(sub(a, b)), normalise(sub(c, b))))));
    const double want = std::acos(std::max(-1.0, std::min(1.0, (upper * upper + lower * lower - dist * dist) / (2 * upper * lower))));
    V3 axis = cross(sub(c, b), sub(a, b));
    if (length(axis) < 1e-4 * upper * lower) {
        const RigNode &rest = body.rig->nodes[leg.thigh];
        axis = rotate(pose.rot[leg.thigh] * conj(rest.rot), v3(1, 0, 0));
    }
    body.turn(pose, leg.knee, axis_angle(axis, now - want));
    body.turn(pose, leg.thigh, arc(sub(pose.pos[leg.ankle], a), sub(target, a)));
    body.turn(pose, leg.ankle, foot * conj(pose.rot[leg.ankle]));
}

} // namespace

V3 sole_of(const Body &body, const Pose &pose, const std::string &side, bool toe) {
    int n = body.rig->node(((toe ? "toe" : "ankle") + side).c_str());
    if (n < 0) n = body.rig->node(("ankle" + side).c_str());
    const RigNode &rest = body.rig->nodes[n];
    const Quat turned = pose.rot[n] * conj(rest.rot);
    return add(pose.pos[n], rotate(turned, v3(0, -(rest.pos.y - body.floor), 0)));
}

V3 sole_point(const Body &body, const Pose &pose, const std::string &side, bool *toe) {
    const V3 heel = sole_of(body, pose, side, false), ball = sole_of(body, pose, side, true);
    /* A centimetre's preference for the ball keeps a flat foot from flickering. */
    const bool on_ball = ball.y < heel.y + 0.01;
    if (toe) *toe = on_ball;
    return on_ball ? ball : heel;
}

void plant_feet(const Body &body, const std::vector<uint8_t> &contacts, std::vector<Pose> &poses) {
    std::vector<V3> targets[2];
    for (int side = 0; side < 2; ++side) {
        const std::string s = side ? "_r" : "_l";
        const std::vector<V3> off = planted_offsets(body, contacts, side ? kRightDown : kLeftDown, s, poses);
        const Leg leg = leg_of(body, s);
        for (size_t i = 0; i < poses.size(); ++i) targets[side].push_back(add(poses[i].pos[leg.ankle], off[i]));
    }
    const std::vector<double> drop = hip_drops(body, poses, targets);
    for (size_t i = 0; i < poses.size(); ++i) {
        for (V3 &p : poses[i].pos) p.y -= drop[i];
        for (int side = 0; side < 2; ++side) solve_leg(body, leg_of(body, side ? "_r" : "_l"), targets[side][i], poses[i]);
    }
}

} // namespace daimotion
