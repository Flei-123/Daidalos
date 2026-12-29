#include "contacts.hpp"
#include "joints.hpp"

#include <algorithm>

namespace daimotion {

namespace {

const double kRestOnOrigin = 0.1;   /* hip heights: a rest pose that stands on y = 0 */
const double kLoopGap = 0.12;       /* radians, mean over joints, that still closes by itself */

bool moves_little(const Motion &m) {
    if (m.frames() < 3) return false;
    double sum = 0;
    for (size_t j = 0; j < m.joints.size(); ++j) sum += angle_between(m.at(0, j), m.at(m.frames() - 1, j));
    return !m.joints.empty() && sum / m.joints.size() < kLoopGap &&
           std::fabs(m.hips.front().y - m.hips.back().y) < 0.05;
}

/* Where the floor is under the moving figure. A rest pose standing on the origin
 * says so itself; else the lowest the feet ever get. */
double floor_of(const Source &s, double hip) {
    const Rig &rig = s.rig;
    double rest_low = rig.at("ankle_l").y;
    for (const char *name : { "ankle_r", "toe_l", "toe_r" })
        if (rig.node(name) >= 0) rest_low = std::min(rest_low, rig.at(name).y);
    const double rest_floor = rig.at("hips").y - hip;
    if (std::fabs(rest_floor) < kRestOnOrigin * hip) return rest_floor;
    double low = 1e30;
    for (const Pose &p : s.frames)
        for (const char *name : { "ankle_l", "ankle_r", "toe_l", "toe_r" })
            if (rig.node(name) >= 0) low = std::min(low, p.pos[rig.node(name)].y);
    return low - (rest_low - rest_floor);
}

/* The T pose relative turn of every mapped joint at one moment. */
std::vector<Quat> local_turns(const Source &s, const Pose &pose, const std::vector<Quat> &to_t) {
    const std::vector<HouseJoint> &house = house_joints();
    std::vector<Quat> world(house.size()), local(house.size());
    for (size_t j = 0; j < house.size(); ++j) {
        const int node = s.rig.node(static_cast<int>(j));
        const int p = house[j].parent;
        const Quat parent = p < 0 ? Quat{} : world[p];
        world[j] = node < 0 ? parent : normalised(pose.rot[node] * conj(s.rig.nodes[node].rot) * conj(to_t[j]));
        local[j] = normalised(conj(parent) * world[j]);
    }
    return local;
}

/* The point of a foot that touches first: under the ankle or under the toe. */
V3 sole(const Rig &rig, const Pose &pose, const char *ankle, const char *toe, double floor) {
    const int a = rig.node(ankle), t = rig.node(toe);
    V3 p = pose.pos[a];
    p.y -= rig.nodes[a].pos.y - floor;
    if (t < 0) return p;
    V3 q = pose.pos[t];
    q.y -= std::max(0.0, rig.nodes[t].pos.y - floor);
    return q.y < p.y ? q : p;
}

void take_travel_out(Motion &m, V3 per_second) {
    for (size_t i = 0; i < m.frames(); ++i) {
        const double t = i / kFps;
        m.hips[i] = sub(m.hips[i], v3(per_second.x * t, 0, per_second.z * t));
    }
}

} // namespace

bool convert(const Source &source, Loop loop, Motion &out, std::string *err) {
    Source s = source;
    const Quat turn = facing(s.rig);
    turn_rig(s.rig, turn);
    for (Pose &p : s.frames)
        for (size_t i = 0; i < p.pos.size(); ++i) {
            p.pos[i] = rotate(turn, p.pos[i]);
            p.rot[i] = turn * p.rot[i];
        }
    const double hip = hip_height(s.rig);
    if (s.frames.size() < 2 || hip <= 0) { *err = s.name + ": no motion or no hip height"; return false; }
    out = Motion();
    out.name = s.name;
    for (size_t j = 0; j < house_joints().size(); ++j)
        if (s.rig.node(static_cast<int>(j)) >= 0) out.joints.push_back(static_cast<int>(j));
    const std::vector<Quat> to_t = t_pose(s.rig);
    const double floor = floor_of(s, hip);
    const int hips = s.rig.node("hips");
    const V3 start = s.frames.front().pos[hips];
    std::vector<std::pair<V3, V3>> feet;
    for (const Pose &p : s.frames) {
        const std::vector<Quat> turns = local_turns(s, p, to_t);
        for (int j : out.joints) out.rot.push_back(turns[j]);
        const V3 at = p.pos[hips];
        out.hips.push_back(mul(v3(at.x - start.x, at.y - floor, at.z - start.z), 1 / hip));
        const auto local = [&](V3 v) { return mul(v3(v.x - start.x, v.y - floor, v.z - start.z), 1 / hip); };
        feet.push_back({ local(sole(s.rig, p, "ankle_l", "toe_l", floor)),
                         local(sole(s.rig, p, "ankle_r", "toe_r", floor)) });
    }
    const V3 travel = mul(v3(out.hips.back().x, 0, out.hips.back().z), 1 / out.duration());
    const V3 missing = find_contacts(feet, travel, out);
    const bool is_loop = loop == Loop::YES || (loop == Loop::AUTO && moves_little(out));
    if (!is_loop) return true;
    take_travel_out(out, travel);
    out.vx = travel.x + missing.x;
    out.vz = travel.z + missing.z;
    close_loop(out);
    return true;
}

} // namespace daimotion
