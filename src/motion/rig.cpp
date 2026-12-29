#include "rig.hpp"

#include "joints.hpp"

#include <algorithm>

namespace daimotion {

namespace {

/* A lowest node this close above zero is a toe standing on the floor y = 0. */
const double kToeAboveFloor = 0.1;

bool mapped(const Rig &rig, const std::string &house) {
    const int i = house_index(house);
    return i >= 0 && rig.node(i) >= 0;
}

V3 bone(const Rig &rig, const std::string &from, const std::string &to) {
    return sub(rig.at(to.c_str()), rig.at(from.c_str()));
}

void straighten(const Rig &rig, const std::string &from, const std::string &to, V3 canonical, std::vector<Quat> &out) {
    if (mapped(rig, from) && mapped(rig, to)) out[house_index(from)] = arc(bone(rig, from, to), canonical);
}

/* Palms face down in the T pose: the index finger lies in front of the little one. */
Quat palm_down(const Rig &rig, const std::string &s, const Quat &turn) {
    if (!mapped(rig, "index1" + s) || !mapped(rig, "little1" + s)) return turn;
    V3 across = rotate(turn, bone(rig, "little1" + s, "index1" + s));
    across.x = 0;
    if (length(across) < 1e-6) return turn;
    return axis_angle(v3(1, 0, 0), -std::atan2(across.y, across.z)) * turn;
}

void arm_t_pose(const Rig &rig, const std::string &s, double side, std::vector<Quat> &out) {
    const V3 outward = v3(side, 0, 0);
    straighten(rig, "shoulder" + s, "elbow" + s, outward, out);
    straighten(rig, "elbow" + s, "wrist" + s, outward, out);
    if (!mapped(rig, "wrist" + s)) return;
    Quat wrist = mapped(rig, "elbow" + s) ? out[house_index("elbow" + s)] : Quat{};
    if (mapped(rig, "middle1" + s)) wrist = arc(bone(rig, "wrist" + s, "middle1" + s), outward);
    wrist = palm_down(rig, s, wrist);
    out[house_index("wrist" + s)] = wrist;
    for (const char *finger : { "index", "middle", "ring", "little" }) {
        const std::string f = finger;
        for (int k = 1; k <= 3; ++k) out[house_index(f + std::to_string(k) + s)] = wrist;
        straighten(rig, f + "1" + s, f + "2" + s, outward, out);
        straighten(rig, f + "2" + s, f + "3" + s, outward, out);
        if (mapped(rig, f + "3" + s)) out[house_index(f + "3" + s)] = out[house_index(f + "2" + s)];
    }
    for (int k = 1; k <= 3; ++k) out[house_index("thumb" + std::to_string(k) + s)] = wrist;
}

} // namespace

int Rig::node(const char *house) const {
    const int i = house_index(house);
    return i < 0 ? -1 : map.node_of[i];
}

V3 Rig::at(const char *house) const {
    const int n = node(house);
    return n < 0 ? v3(0, 0, 0) : nodes[n].pos;
}

bool finish_rig(Rig &rig, std::string *err) {
    std::vector<std::string> names;
    std::vector<int> parents;
    for (const RigNode &n : rig.nodes) {
        names.push_back(n.name);
        parents.push_back(n.parent);
    }
    rig.map = map_names(names, parents);
    const std::string missing = missing_joints(rig.map);
    if (missing.empty()) return true;
    std::string seen;
    for (size_t i = 0; i < rig.map.unused.size() && i < 12; ++i) seen += " " + rig.map.unused[i];
    if (err) *err = "skeleton lacks " + missing + (seen.empty() ? "" : "; names that mean nothing:" + seen);
    return false;
}

Quat facing(const Rig &rig) {
    V3 up = sub(rig.at("head"), rig.at("hips"));
    /* Snapped to an axis: a hunched figure must not be straightened. */
    const double ax = std::fabs(up.x), ay = std::fabs(up.y), az = std::fabs(up.z);
    up = ay >= ax && ay >= az ? v3(0, up.y, 0) : az >= ax ? v3(0, 0, up.z) : v3(up.x, 0, 0);
    const Quat raise = arc(up, v3(0, 1, 0));
    const V3 left = rotate(raise, sub(rig.at("thigh_l"), rig.at("thigh_r")));
    return axis_angle(v3(0, 1, 0), std::atan2(left.z, left.x)) * raise;
}

void turn_rig(Rig &rig, const Quat &turn) {
    for (RigNode &n : rig.nodes) {
        n.pos = rotate(turn, n.pos);
        n.rot = turn * n.rot;
    }
}

std::vector<Quat> t_pose(const Rig &rig) {
    std::vector<Quat> out(house_joints().size());
    for (const char *side : { "_l", "_r" }) {
        const std::string s = side;
        arm_t_pose(rig, s, s == "_l" ? 1 : -1, out);
        straighten(rig, "thigh" + s, "knee" + s, v3(0, -1, 0), out);
        straighten(rig, "knee" + s, "ankle" + s, v3(0, -1, 0), out);
    }
    return out;
}

double hip_height(const Rig &rig) {
    double lowest = rig.at("hips").y, highest = lowest;
    for (const char *name : { "ankle_l", "ankle_r", "toe_l", "toe_r" })
        if (rig.node(name) >= 0) lowest = std::min(lowest, rig.at(name).y);
    for (const RigNode &n : rig.nodes) highest = std::max(highest, n.pos.y);
    const double floor = lowest > 0 && lowest < (highest - lowest) * kToeAboveFloor ? 0 : lowest;
    return rig.at("hips").y - floor;
}

} // namespace daimotion
