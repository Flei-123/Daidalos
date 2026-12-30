#include "retarget.hpp"
#include "quadruped_walk.hpp"

#include "body.hpp"
#include "joints.hpp"

#include <algorithm>

namespace daimotion {

void Body::turn(Pose &pose, int n, const Quat &q) const {
    const V3 pivot = pose.pos[n];
    for (int i = n; i < static_cast<int>(pose.pos.size()); ++i) {
        if (!below(i, n)) continue;
        pose.pos[i] = add(pivot, rotate(q, sub(pose.pos[i], pivot)));
        pose.rot[i] = normalised(q * pose.rot[i]);
    }
}

bool Body::below(int node, int ancestor) const {
    while (node > ancestor) node = rig->nodes[node].parent;
    return node == ancestor;
}

namespace {

struct Figure {
    Body              body;
    Rig               rig;   /* turned to face +Z */
    Quat              turn;
    std::vector<Quat> to_t;
    std::vector<int>  joint_of;   /* per node the house joint, -1 */
    std::vector<int>  takes;      /* per house joint the one whose turn its node shows */
};

/* A spine or neck joint the figure lacks hands its turn to the parent. */
std::vector<int> turn_takers(const Rig &rig) {
    const std::vector<HouseJoint> &house = house_joints();
    std::vector<int> takes(house.size());
    for (size_t j = 0; j < house.size(); ++j) takes[j] = static_cast<int>(j);
    for (const char *name : { "upper_chest", "chest", "neck" }) {
        const int j = house_index(name);
        if (rig.node(j) >= 0) continue;
        for (int p = house[j].parent; p >= 0; p = house[p].parent)
            if (rig.node(p) >= 0) { takes[p] = takes[j]; break; }
    }
    return takes;
}

void open_figure(const Rig &figure, Figure &f) {
    f.rig = figure;
    f.turn = facing(figure);
    turn_rig(f.rig, f.turn);
    f.to_t = t_pose(f.rig);
    f.joint_of.assign(f.rig.nodes.size(), -1);
    for (size_t j = 0; j < house_joints().size(); ++j)
        if (f.rig.node(static_cast<int>(j)) >= 0) f.joint_of[f.rig.node(static_cast<int>(j))] = static_cast<int>(j);
    f.takes = turn_takers(f.rig);
    f.body.rig = &f.rig;
    f.body.hip = hip_height(f.rig);
    f.body.floor = f.rig.at("hips").y - f.body.hip;
}

/* The turn from the T pose of every house joint in frame `i`. */
std::vector<Quat> turns_at(const Motion &m, size_t i) {
    const std::vector<HouseJoint> &house = house_joints();
    std::vector<Quat> local(house.size()), world(house.size());
    for (size_t k = 0; k < m.joints.size(); ++k) local[m.joints[k]] = m.at(i, k);
    for (size_t j = 0; j < house.size(); ++j)
        world[j] = house[j].parent < 0 ? local[j] : normalised(world[house[j].parent] * local[j]);
    return world;
}

Pose pose_at(const Figure &f, const Motion &m, size_t i, V3 hips_at) {
    const std::vector<Quat> turns = turns_at(m, i);
    const int hips = f.rig.node("hips");
    Pose pose;
    for (size_t n = 0; n < f.rig.nodes.size(); ++n) {
        const RigNode &node = f.rig.nodes[n];
        const int p = node.parent, j = f.joint_of[n];
        const Quat carried = p < 0 ? Quat{} : pose.rot[p] * conj(f.rig.nodes[p].rot);
        const Quat rot = j >= 0 ? turns[f.takes[j]] * f.to_t[j] * node.rot : carried * node.rot;
        V3 pos = p < 0 ? node.pos : add(pose.pos[p], rotate(carried, sub(node.pos, f.rig.nodes[p].pos)));
        if (static_cast<int>(n) == hips) pos = hips_at;
        pose.pos.push_back(pos);
        pose.rot.push_back(normalised(rot));
    }
    return pose;
}

V3 travel_at(const Figure &f, const Motion &m, double frame) {
    return mul(v3(m.vx, 0, m.vz), frame / kFps * f.body.hip);
}

/* A loop is posed three times in a row, so its seam is corrected like any
 * other moment; the middle round is the result. */
std::vector<Pose> posed(const Figure &f, const Motion &m, std::vector<uint8_t> &contacts, size_t *first) {
    const size_t period = m.frames() - 1, rounds = m.loop ? 3 : 1;
    const size_t count = m.loop ? period * rounds + 1 : m.frames();
    const V3 rest = f.rig.at("hips");
    std::vector<Pose> poses;
    for (size_t i = 0; i < count; ++i) {
        const size_t k = m.loop ? i % period : i;
        const V3 h = m.hips[k];
        const V3 at = add(v3(rest.x + h.x * f.body.hip, f.body.floor + h.y * f.body.hip, rest.z + h.z * f.body.hip),
                          travel_at(f, m, static_cast<double>(i)));
        poses.push_back(pose_at(f, m, k, at));
        contacts.push_back(m.contacts[k]);
    }
    *first = m.loop ? period : 0;
    return poses;
}

/* How much harder any joint changes its step at the seam than it ever does
 * inside the motion: 0 means the seam cannot be told from the rest. */
double seam_jump_cm(const Figure &f, const std::vector<Pose> &poses, size_t first, size_t count) {
    const int hips = f.rig.node("hips");
    const size_t seam = first + count - 1;   /* a loop is posed thrice: there is a frame after it */
    double worst = 0;
    for (size_t n = 0; n < f.rig.nodes.size(); ++n) {
        const auto at = [&](size_t i) { return sub(poses[i].pos[n], poses[i].pos[hips]); };
        const auto bend = [&](size_t i) { return length(add(sub(at(i + 1), mul(at(i), 2)), at(i - 1))); };
        double usual = 0;
        for (size_t i = first + 1; i < seam; ++i) usual = std::max(usual, bend(i));
        worst = std::max(worst, 100 * (bend(seam) - usual));
    }
    return worst;
}

void measure(const Figure &f, const std::vector<uint8_t> &contacts, const std::vector<Pose> &poses, size_t first,
             size_t count, bool loop, Quality &q) {
    for (int side = 0; side < 2; ++side) {
        const std::string s = side ? "_r" : "_l";
        const uint8_t bit = side ? kRightDown : kLeftDown;
        for (size_t i = first + 1; i < first + count; ++i) {
            bool toe = false;
            V3 now = sole_point(f.body, poses[i], s, &toe);
            if (!(contacts[i] & contacts[i - 1] & bit)) continue;
            const V3 step = sub(now, sole_of(f.body, poses[i - 1], s, toe));
            q.slide_cm = std::max(q.slide_cm, 100 * std::sqrt(step.x * step.x + step.z * step.z));
        }
        for (size_t i = first; i < first + count; ++i)
            q.sink_cm = std::max(q.sink_cm, 100 * (f.body.floor - sole_point(f.body, poses[i], s).y));
    }
    if (loop && count >= 3) q.loop_jump_cm = seam_jump_cm(f, poses, first, count);
}

void push(NodeTrack &t, double time, const double *v, int width) {
    t.times.push_back(static_cast<float>(time));
    for (int k = 0; k < width; ++k) t.values.push_back(static_cast<float>(v[k]));
}

/* Back to local transforms in the figure's own space. */
void emit(const Figure &f, const Motion &m, const std::vector<Pose> &poses, size_t first, Retargeted &out) {
    const Quat back = conj(f.turn);
    const int hips = f.rig.node("hips"), above = f.rig.nodes[hips].parent;
    for (size_t n = 0; n < f.rig.nodes.size(); ++n) {
        if (f.joint_of[n] < 0) continue;
        const RigNode &node = f.rig.nodes[n];
        NodeTrack turn, move;
        turn.node = move.node = static_cast<int>(n);
        move.rotation = false;
        Quat previous;
        for (size_t i = 0; i < m.frames(); ++i) {
            const Pose &pose = poses[first + i];
            const Quat parent = node.parent < 0 ? Quat{} : back * pose.rot[node.parent];
            Quat q = normalised(conj(parent) * (back * pose.rot[n]));
            /* The short way round between neighbouring keys. */
            if (i && q.x * previous.x + q.y * previous.y + q.z * previous.z + q.w * previous.w < 0)
                q = { -q.x, -q.y, -q.z, -q.w };
            previous = q;
            const double values[4] = { q.x, q.y, q.z, q.w };
            push(turn, i / kFps, values, 4);
            if (static_cast<int>(n) != hips) continue;
            const V3 travel = travel_at(f, m, static_cast<double>(first + i));
            const V3 world = rotate(back, sub(pose.pos[n], travel));
            const V3 origin = above < 0 ? v3(0, 0, 0) : rotate(back, f.rig.nodes[above].pos);
            const V3 local = mul(rotate(conj(parent), sub(world, origin)), 1 / node.scale);
            out.path.push_back(sub(world, rotate(back, f.rig.nodes[hips].pos)));
            const double at[3] = { local.x, local.y, local.z };
            push(move, i / kFps, at, 3);
        }
        out.tracks.push_back(turn);
        if (!move.times.empty()) out.tracks.push_back(move);
    }
}

} // namespace

bool retarget(const Motion &motion, const Rig &figure, Retargeted &out, std::string *err) {
    if (motion.frames() < 2) { *err = motion.name + ": the motion is empty"; return false; }
    if (is_four_legged(figure)) {
        if (motion.name == "walk") return quadruped_walk(figure, out, err);
        *err = motion.name + ": library motions are for two legs, a four legged figure only walks";
        return false;
    }
    Figure f;
    open_figure(figure, f);
    if (f.body.hip <= 0) { *err = "the figure's hips are not above its feet"; return false; }
    std::vector<uint8_t> contacts;
    size_t first = 0;
    std::vector<Pose> poses = posed(f, motion, contacts, &first);
    clear_arms(f.body, poses);
    plant_feet(f.body, contacts, poses);
    out = Retargeted();
    out.duration = motion.duration();
    out.loop = motion.loop;
    out.contacts = motion.contacts;
    const V3 speed = rotate(conj(f.turn), v3(motion.vx * f.body.hip, 0, motion.vz * f.body.hip));
    out.speed_x = speed.x;
    out.speed_z = speed.z;
    measure(f, contacts, poses, first, motion.frames(), motion.loop, out.quality);
    emit(f, motion, poses, first, out);
    return true;
}

} // namespace daimotion
