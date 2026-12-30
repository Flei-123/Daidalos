#include "quadruped_trunk.hpp"

#include <algorithm>

namespace daimotion {

namespace {

/* Half amplitudes. Heights are shares of the leg (shoulder or hip joint to paw);
 * horses walking in hand move pelvis, withers and head about 7, 3 and 10 cm from
 * low to high (Rhodin et al. 2022, PMC9657284), cows pelvis and withers about
 * 4.5 cm (PMC8294546). */
const double kHindBob = 0.03;
const double kForeBob = 0.017;
const double kShoulderSlide = 0.03;
const double kDegree = kPi / 180;
const double kPelvisYaw = 4 * kDegree, kPelvisRoll = 4 * kDegree;
const double kChestYaw = 3 * kDegree, kChestRoll = 2.5 * kDegree;
const double kNeckNod = 5 * kDegree;
const double kHeadNod = 1.5 * kDegree;   /* what is left of the nod at the level head */
const double kNeckFollows = 0.5;         /* share of the chest's turn the neck keeps */

const V3 kUp = { 0, 1, 0 };

/* 1 at `peak`, `per_cycle` times a cycle. */
double wave(double u, double peak, int per_cycle) { return std::cos(2 * kPi * per_cycle * (u - peak)); }

} // namespace

Trunk::Trunk(const Rig &rig, V3 forward, double leg_length, const Footfall &steps)
    : forward_(forward), side_(cross(forward, kUp)), leg_(leg_length), steps_(steps) {
    hips_ = rig.node("hips");
    spine_ = node_named(rig, "spine");
    chest_ = node_named(rig, "chest");
    upper_chest_ = rig.node("upper_chest");
    neck_ = node_named(rig, "neck");
    head_ = node_named(rig, "head");
    shoulder_[0] = node_named(rig, "shoulder_l");
    shoulder_[1] = node_named(rig, "shoulder_r");
    span_ = dot(sub(rig.at("upper_chest"), rig.at("hips")), forward_);
    for (int node : { hips_, spine_, chest_, upper_chest_, neck_, head_ })
        if (node >= 0) turned_.push_back(node);
    moved_ = { hips_, shoulder_[0], shoulder_[1] };
}

void Trunk::pose(double u, double drop, Posture &posture) const {
    pose_back(u, drop, posture);
    pose_head(u, posture);
    pose_shoulders(u, posture);
}

/* Hips or chest: the side of the swinging leg hangs lower and travels forwards. */
Quat Trunk::girdle(double u, double foot, double yaw, double roll, double pitch) const {
    const double mid_swing = foot + (1 + steps_.duty) / 2;
    /* negative about up is left side forwards: furthest when the left foot lands */
    return axis_angle(kUp, -yaw * wave(u, foot, 1)) * axis_angle(side_, pitch) *
           axis_angle(forward_, -roll * wave(u, mid_swing, 1));
}

/* Each girdle vaults over its standing legs, so it is highest at mid stance of
 * either one; the quarter cycle between the pairs tilts the back. */
void Trunk::pose_back(double u, double drop, Posture &posture) const {
    const double hind = kHindBob * leg_ * wave(u, steps_.hind_left + steps_.duty / 2, 2);
    const double fore = kForeBob * leg_ * wave(u, steps_.fore_left + steps_.duty / 2, 2);
    const double pitch = std::atan2(fore - hind, std::max(span_, 1e-9));
    const Quat hips = girdle(u, steps_.hind_left, kPelvisYaw, kPelvisRoll, pitch);
    const Quat chest = girdle(u, steps_.fore_left, kChestYaw, kChestRoll, pitch);
    posture.shift(hips_, mul(kUp, hind - drop));
    posture.turn(hips_, hips);
    if (spine_ >= 0) posture.turn(spine_, nlerp(hips, chest, 1.0 / 3));
    if (chest_ >= 0) posture.turn(chest_, nlerp(hips, chest, 2.0 / 3));
    posture.turn(upper_chest_, chest);
}

/* The head is lowest while a fore leg carries the chest highest, and takes out
 * what the trunk does underneath it. */
void Trunk::pose_head(double u, Posture &posture) const {
    const double nod = wave(u, steps_.fore_left + steps_.duty / 2, 2);
    const Quat chest = girdle(u, steps_.fore_left, kChestYaw, kChestRoll, 0);
    if (neck_ >= 0)
        posture.turn(neck_, nlerp(Quat{}, chest, kNeckFollows) * axis_angle(side_, -kNeckNod * nod));
    if (head_ >= 0) posture.turn(head_, axis_angle(side_, -kHeadNod * nod));
}

void Trunk::pose_shoulders(double u, Posture &posture) const {
    for (int i = 0; i < 2; ++i) {
        const double reach = wave(u, steps_.fore_left + 0.5 * i, 1);
        if (shoulder_[i] >= 0) posture.shift(shoulder_[i], mul(forward_, kShoulderSlide * leg_ * reach));
    }
}

} // namespace daimotion
