// Keeps arms outside the trunk of figures broader than the performer.
#include "body.hpp"

#include <algorithm>

namespace daimotion {

namespace {

const double kTrunkOfShoulders = 0.6;   /* radius guess where the rig says none */
const double kArmOfTrunk = 0.25;
const double kStep = 3 * kPi / 180, kMost = 45 * kPi / 180;
const int kSmooth = 3;

double trunk_radius(const Body &b) {
    double r = 0;
    for (const char *name : { "chest", "spine", "hips" })
        if (b.rig->node(name) >= 0) r = std::max(r, b.rig->nodes[b.rig->node(name)].radius);
    return r > 0 ? r : kTrunkOfShoulders * std::fabs(b.rig->at("shoulder_l").x - b.rig->at("hips").x);
}

double distance_to(V3 p, V3 a, V3 b) {
    const V3 ab = sub(b, a);
    const double t = std::max(0.0, std::min(1.0, dot(sub(p, a), ab) / std::max(1e-9, dot(ab, ab))));
    return length(sub(p, add(a, mul(ab, t))));
}

/* The turn about the figure's forward axis that frees wrist and elbow. */
double needed(const Body &body, Pose pose, const std::string &s, double side, double keep_out) {
    const int shoulder = body.rig->node(("shoulder" + s).c_str()), wrist = body.rig->node(("wrist" + s).c_str());
    const int elbow = body.rig->node(("elbow" + s).c_str()), hips = body.rig->node("hips");
    const int neck = body.rig->node("neck") >= 0 ? body.rig->node("neck") : body.rig->node("head");
    const V3 forward = rotate(pose.rot[hips] * conj(body.rig->nodes[hips].rot), v3(0, 0, 1));
    const Quat step = axis_angle(forward, side * kStep);
    double angle = 0;
    while (angle < kMost) {
        const V3 a = pose.pos[hips], b = pose.pos[neck];
        if (distance_to(pose.pos[wrist], a, b) >= keep_out && distance_to(pose.pos[elbow], a, b) >= keep_out) break;
        body.turn(pose, shoulder, step);
        angle += kStep;
    }
    return angle;
}

void clear_side(const Body &body, const std::string &s, double side, std::vector<Pose> &poses) {
    const double keep_out = trunk_radius(body) * (1 + kArmOfTrunk);
    std::vector<double> raw;
    for (const Pose &p : poses) raw.push_back(needed(body, p, s, side, keep_out));
    const int count = static_cast<int>(poses.size()), shoulder = body.rig->node(("shoulder" + s).c_str());
    const int hips = body.rig->node("hips");
    for (int i = 0; i < count; ++i) {
        double sum = 0;
        int used = 0;
        for (int k = std::max(0, i - kSmooth); k <= std::min(count - 1, i + kSmooth); ++k, ++used) sum += raw[k];
        if (sum <= 0) continue;
        const V3 forward = rotate(poses[i].rot[hips] * conj(body.rig->nodes[hips].rot), v3(0, 0, 1));
        body.turn(poses[i], shoulder, axis_angle(forward, side * sum / used));
    }
}

} // namespace

void clear_arms(const Body &body, std::vector<Pose> &poses) {
    clear_side(body, "_l", 1, poses);
    clear_side(body, "_r", -1, poses);
}

} // namespace daimotion
