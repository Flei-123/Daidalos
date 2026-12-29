// Fits the house skeleton into a standing figure with arms held away from the
// body (T or A pose). Heights are shares of the body height of an adult.
#include "autorig.hpp"
#include "points.hpp"

namespace daimotion {
namespace autorig {

using daimodel::Skeleton;

namespace {

const double kAnkle = 0.047, kKnee = 0.285, kHipJoint = 0.525, kSpine = 0.585, kChest = 0.655, kUpper = 0.72,
             kShoulder = 0.81, kNeck = 0.845, kHead = 0.885;
const double kHandShare = 0.10;   /* wrist to fingertip, of the height */
const double kSlice = 0.012;      /* half height of a cut through the body */

struct Body {
    std::vector<V3> points;
    Box             box;
    double          h = 0, cx = 0;

    double y(double share) const { return box.low.y + share * h; }
    bool near(const V3 &p, double share) const { return std::fabs(p.y - y(share)) < kSlice * h; }
};

/* The half width of the cluster around the middle line: arms are cut off by the
 * air between them and the trunk. */
double trunk_half_width(const Body &b, double share) {
    std::vector<double> x;
    for (const V3 &p : b.points)
        if (b.near(p, share)) x.push_back(std::fabs(p.x - b.cx));
    std::sort(x.begin(), x.end());
    for (size_t i = 1; i < x.size(); ++i)
        if (x[i] - x[i - 1] > 0.02 * b.h) return x[i - 1];
    return x.empty() ? 0.1 * b.h : x.back();
}

void add_joint(Skeleton &sk, const std::string &name, const std::string &parent, V3 at, double radius) {
    sk.joints.push_back({ name, parent.empty() ? -1 : sk.find(parent), at, radius });
}

/* Front to back the legs tell where the body stands: a pack, a belly or a coat
 * shifts the middle of the trunk, a knee they do not reach. */
double standing_z(const Body &b) {
    return centre_of(b.points, v3(0, 0, 0), [&](const V3 &p) { return b.near(p, kKnee); }).z;
}

void fit_trunk(const Body &b, Skeleton &sk) {
    const double z = standing_z(b);
    const auto middle = [&](double share) { return v3(b.cx, b.y(share), z); };
    add_joint(sk, "hips", "", middle(kHipJoint), 0.075 * b.h);
    add_joint(sk, "spine", "hips", middle(kSpine), 0.07 * b.h);
    add_joint(sk, "chest", "spine", middle(kChest), 0.075 * b.h);
    add_joint(sk, "upper_chest", "chest", middle(kUpper), 0.075 * b.h);
    add_joint(sk, "neck", "upper_chest", middle(kNeck), 0.035 * b.h);
    add_joint(sk, "head", "neck", middle(kHead), 0.06 * b.h);
    add_joint(sk, "crown", "head", v3(b.cx, b.box.high.y, sk.joints.back().pos.z), 0.05 * b.h);
}

bool fit_leg(const Body &b, double side, const std::string &s, Skeleton &sk) {
    const auto cut = [&](double share) {
        const V3 fallback = v3(b.cx + side * 0.055 * b.h, b.y(share), sk.joints[0].pos.z);
        V3 c = centre_of(b.points, fallback, [&](const V3 &p) {
            return b.near(p, share) && side * (p.x - b.cx) > 0 && side * (p.x - b.cx) < 0.16 * b.h;
        });
        c.y = b.y(share);
        return c;
    };
    const V3 knee = cut(kKnee), ankle = cut(kAnkle);
    V3 hip = cut(0.45);
    hip.y = b.y(kHipJoint - 0.015);
    double front = ankle.z;
    for (const V3 &p : b.points)
        if (p.y < b.y(0.04) && side * (p.x - b.cx) > 0 && std::fabs(p.x - ankle.x) < 0.07 * b.h)
            front = std::max<double>(front, p.z);
    add_joint(sk, "thigh" + s, "hips", hip, 0.05 * b.h);
    add_joint(sk, "knee" + s, "thigh" + s, knee, 0.035 * b.h);
    add_joint(sk, "ankle" + s, "knee" + s, ankle, 0.025 * b.h);
    add_joint(sk, "toe" + s, "ankle" + s, v3(ankle.x, b.y(0.012), ankle.z + 0.65 * (front - ankle.z)), 0.02 * b.h);
    add_joint(sk, "toe_tip" + s, "toe" + s, v3(ankle.x, b.y(0.012), front), 0.015 * b.h);
    return true;
}

bool fit_arm(const Body &b, double side, const std::string &s, Skeleton &sk, std::string *err) {
    const double half = std::max(trunk_half_width(b, kChest), 0.07 * b.h);
    const V3 chest = sk.joints[sk.find("upper_chest")].pos;
    const V3 shoulder = v3(b.cx + side * std::min(half * 0.95, 0.125 * b.h), b.y(kShoulder), chest.z);
    /* With the arms held out, the fingertips are the outermost points of the body. */
    V3 tip = shoulder;
    for (const V3 &p : b.points)
        if (p.y > b.y(0.33) && side * (p.x - tip.x) > 0) tip = p;
    const double reach = length(sub(tip, shoulder));
    if (reach < 0.25 * b.h) {
        if (err) *err = "no arm found on the " + std::string(side > 0 ? "left" : "right") +
                        " side: the model has to stand with its arms held away from the body";
        return false;
    }
    const V3 along = mul(sub(tip, shoulder), 1 / reach);
    const V3 end = sub(tip, mul(along, std::min(kHandShare * b.h, reach * 0.3)));
    const auto snap = [&](V3 guess) {
        return centre_of(b.points, guess, [&](const V3 &p) {
            const V3 d = sub(p, guess);
            return std::fabs(daimodel::dot(d, along)) < kSlice * b.h && length(d) < 0.07 * b.h;
        });
    };
    const V3 wrist = snap(end), elbow = snap(add(shoulder, mul(sub(end, shoulder), 0.52)));
    add_joint(sk, "clavicle" + s, "upper_chest", v3(b.cx + side * 0.015 * b.h, b.y(kShoulder - 0.02), chest.z), 0.04 * b.h);
    add_joint(sk, "shoulder" + s, "clavicle" + s, shoulder, 0.035 * b.h);
    add_joint(sk, "elbow" + s, "shoulder" + s, elbow, 0.026 * b.h);
    add_joint(sk, "wrist" + s, "elbow" + s, wrist, 0.018 * b.h);
    add_joint(sk, "hand" + s, "wrist" + s, tip, 0.015 * b.h);
    return true;
}

} // namespace

bool fit_biped(const TriMesh &mesh, Skeleton &out, std::string *err) {
    Body b;
    b.box = box_of(mesh.pos);
    b.h = b.box.high.y - b.box.low.y;
    if (b.h <= 0) { if (err) *err = "the model has no height"; return false; }
    b.points = surface_points(mesh, b.h * 0.008);
    /* the trunk's middle, which a bag or a tool on one side does not move */
    b.cx = centre_of(b.points, v3(0, 0, 0), [&](const V3 &p) { return b.near(p, kHead + 0.05); }).x;
    out.joints.clear();
    fit_trunk(b, out);
    for (double side : { 1.0, -1.0 }) {
        const std::string s = side > 0 ? "_l" : "_r";
        if (!fit_arm(b, side, s, out, err) || !fit_leg(b, side, s, out)) return false;
    }
    return true;
}

} // namespace autorig
} // namespace daimotion
