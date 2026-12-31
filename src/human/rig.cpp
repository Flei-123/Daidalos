#include "rig.hpp"

#include <algorithm>
#include <map>

namespace daihuman {

using namespace daimodel;

namespace {

/* A joint sits in the middle of a small cube that every shape moves along. */
struct JointPlace { const char *name, *parent, *cube; double radius; };

/* "*" is the side: every such line stands for two joints. */
const JointPlace JOINTS[] = {
    { "hips", "", "joint-pelvis", 0.16 },
    { "spine", "hips", "joint-spine-3", 0.15 },
    { "chest", "spine", "joint-spine-2", 0.15 },
    { "upper_chest", "chest", "joint-spine-1", 0.15 },
    { "neck", "upper_chest", "joint-neck", 0.07 },
    { "head", "neck", "joint-head", 0.1 },
    { "crown", "head", "joint-head-2", 0.09 },
    { "jaw", "head", "joint-mouth", 0.05 },
    { "eye_*", "head", "joint-*-eye", 0.015 },
    { "clavicle_*", "upper_chest", "joint-*-clavicle", 0.05 },
    { "shoulder_*", "clavicle_*", "joint-*-shoulder", 0.06 },
    { "elbow_*", "shoulder_*", "joint-*-elbow", 0.045 },
    { "wrist_*", "elbow_*", "joint-*-hand", 0.03 },
    { "hand_*", "wrist_*", "joint-*-finger-3-1", 0.03 },
    { "thumb1_*", "wrist_*", "joint-*-finger-1-1", 0.012 },
    { "thumb2_*", "thumb1_*", "joint-*-finger-1-2", 0.011 },
    { "thumb3_*", "thumb2_*", "joint-*-finger-1-3", 0.01 },
    { "thumb_tip_*", "thumb3_*", "joint-*-finger-1-4", 0.008 },
    { "index1_*", "wrist_*", "joint-*-finger-2-1", 0.01 },
    { "index2_*", "index1_*", "joint-*-finger-2-2", 0.009 },
    { "index3_*", "index2_*", "joint-*-finger-2-3", 0.008 },
    { "index_tip_*", "index3_*", "joint-*-finger-2-4", 0.007 },
    { "middle1_*", "wrist_*", "joint-*-finger-3-1", 0.01 },
    { "middle2_*", "middle1_*", "joint-*-finger-3-2", 0.009 },
    { "middle3_*", "middle2_*", "joint-*-finger-3-3", 0.008 },
    { "middle_tip_*", "middle3_*", "joint-*-finger-3-4", 0.007 },
    { "ring1_*", "wrist_*", "joint-*-finger-4-1", 0.01 },
    { "ring2_*", "ring1_*", "joint-*-finger-4-2", 0.009 },
    { "ring3_*", "ring2_*", "joint-*-finger-4-3", 0.008 },
    { "ring_tip_*", "ring3_*", "joint-*-finger-4-4", 0.007 },
    { "little1_*", "wrist_*", "joint-*-finger-5-1", 0.009 },
    { "little2_*", "little1_*", "joint-*-finger-5-2", 0.008 },
    { "little3_*", "little2_*", "joint-*-finger-5-3", 0.007 },
    { "little_tip_*", "little3_*", "joint-*-finger-5-4", 0.006 },
    { "thigh_*", "hips", "joint-*-upper-leg", 0.08 },
    { "knee_*", "thigh_*", "joint-*-knee", 0.055 },
    { "ankle_*", "knee_*", "joint-*-ankle", 0.04 },
    { "toe_*", "ankle_*", "joint-*-foot-1", 0.035 },
    { "toe_tip_*", "toe_*", "joint-*-foot-2", 0.02 },
};

/* Which house joints take over a published bone, and what share of its hold. The
 * first line whose name begins the bone's name counts; the face hangs on the head. */
struct Takeover { const char *bone, *joint; double share; const char *other; };
const Takeover TAKEOVERS[] = {
    { "root", "hips", 1, "" },             { "pelvis", "hips", 1, "" },
    { "spine05", "hips", 1, "" },          { "spine04", "hips", 0.5, "spine" },
    { "spine03", "spine", 1, "" },         { "spine02", "chest", 1, "" },
    { "spine01", "upper_chest", 1, "" },   { "breast", "upper_chest", 1, "" },
    { "neck01", "neck", 1, "" },           { "neck02", "neck", 1, "" },
    { "neck03", "neck", 0.5, "head" },     { "jaw", "jaw", 1, "" },
    { "tongue", "jaw", 1, "" },            { "eye.", "eye_*", 1, "" },
    { "special04", "jaw", 1, "" },         { "oris01", "jaw", 1, "" },
    { "oris07", "jaw", 1, "" },            { "clavicle", "clavicle_*", 1, "" },
    { "shoulder01", "clavicle_*", 0.5, "shoulder_*" },
    { "upperarm", "shoulder_*", 1, "" },   { "lowerarm", "elbow_*", 1, "" },
    { "wrist", "wrist_*", 1, "" },         { "metacarpal", "wrist_*", 1, "" },
    { "finger1-", "thumb#_*", 1, "" },     { "finger2-", "index#_*", 1, "" },
    { "finger3-", "middle#_*", 1, "" },    { "finger4-", "ring#_*", 1, "" },
    { "finger5-", "little#_*", 1, "" },    { "upperleg01", "hips", 0.35, "thigh_*" },
    { "upperleg02", "thigh_*", 1, "" },    { "lowerleg", "knee_*", 1, "" },
    { "foot", "ankle_*", 1, "" },          { "toe", "toe_*", 1, "" },
    { "", "head", 1, "" },
};

const char SIDES[] = { 'l', 'r' };

std::string with(std::string text, char mark, char value) {
    std::replace(text.begin(), text.end(), mark, value);
    return text;
}

bool cube_centre(const Pack &pack, const std::vector<V3> &points, const std::string &cube, V3 *out) {
    const auto found = pack.groups.find(cube);
    if (found == pack.groups.end()) return false;
    std::vector<uint16_t> corners;
    for (const Quad &q : found->second) corners.insert(corners.end(), q.v.begin(), q.v.end());
    std::sort(corners.begin(), corners.end());
    corners.erase(std::unique(corners.begin(), corners.end()), corners.end());
    V3 sum = v3(0, 0, 0);
    for (uint16_t c : corners) sum = add(sum, points[c]);
    *out = mul(sum, 1.0 / double(corners.size()));
    return true;
}

bool add_joint(const Pack &pack, const std::vector<V3> &points, const JointPlace &place, char side, Skeleton *out, std::string *err) {
    Joint j;
    j.name = with(place.name, '*', side);
    j.radius = place.radius;
    if (*place.parent) j.parent = out->find(with(place.parent, '*', side));
    if (!cube_centre(pack, points, with(place.cube, '*', side), &j.pos))
        return fail(err, "human: the body data has no " + with(place.cube, '*', side));
    out->joints.push_back(j);
    return true;
}

bool make_joints(const Pack &pack, const std::vector<V3> &points, Skeleton *out, std::string *err) {
    for (const JointPlace &place : JOINTS)
        for (char side : SIDES) {
            if (!add_joint(pack, points, place, side, out, err)) return false;
            if (!std::strchr(place.name, '*')) break;
        }
    return true;
}

std::vector<std::pair<uint8_t, float>> takers(const std::string &bone, const Skeleton &sk) {
    const char side = !bone.empty() && bone.back() == 'R' ? 'r' : 'l';
    for (const Takeover &t : TAKEOVERS) {
        const std::string begin = t.bone;
        if (bone.compare(0, begin.size(), begin) != 0) continue;
        const char digit = bone.size() > begin.size() ? bone[begin.size()] : '1';
        const auto joint = [&](const char *name) { return uint8_t(std::max(0, sk.find(with(with(name, '*', side), '#', digit)))); };
        std::vector<std::pair<uint8_t, float>> out{ { joint(t.joint), float(t.share) } };
        if (*t.other) out.push_back({ joint(t.other), float(1 - t.share) });
        return out;
    }
    return {};
}

/* The way the arm hangs in every figure of the engine: 31 degrees off the body, the
 * palm turned to the thigh. Clips are written against that pose. */
const double UPPER_ARM[] = { 0.515, -0.857, -0.034 }, FOREARM[] = { 0.446, -0.873, 0.194 };
/* How far an ankle stands outside of its hip; thick thighs need the room. */
const double STANCE = 0.02;
/* A hand at rest: how much of the spread goes, and degrees per part of a finger. */
const double RADIANS = 0.017453292519943295, CLOSER = 0.8, THUMB_CLOSER = 0.35, BENT[] = { 15, 22, 13 };

/* Which way the back of a hand looks: `ahead` along the fingers, `to_index` from the little finger to the index one. */
V3 back_of_hand(char side, V3 ahead, V3 to_index) { return mul(cross(to_index, ahead), side == 'l' ? 1 : -1); }

class RestPose {
public:
    RestPose(Rig &rig, const Skeleton &from) : rig_(rig), from_(from) { rig.rest.assign(rig.bones.size(), Motion{}); }

    void arm(char side) {
        const double out = side == 'l' ? 1 : -1;
        const V3 shoulder = at("shoulder_*", side), elbow = at("elbow_*", side), wrist = at("wrist_*", side);
        const V3 along_upper = v3(UPPER_ARM[0] * out, UPPER_ARM[1], UPPER_ARM[2]), along_fore = v3(FOREARM[0] * out, FOREARM[1], FOREARM[2]);
        const Quat upper = between(sub(elbow, shoulder), along_upper);
        const V3 new_elbow = add(shoulder, turn(upper, sub(elbow, shoulder)));
        const Quat fore = between(turn(upper, sub(wrist, elbow)), along_fore) * upper;
        const V3 new_wrist = add(new_elbow, turn(fore, sub(wrist, elbow)));
        const Quat palm = palm_turn(side, fore, along_fore);
        set("shoulder01", side, Motion::about_point(part_of(upper, 0.5), shoulder, shoulder));
        set("upperarm", side, Motion::about_point(upper, shoulder, shoulder));
        set("lowerarm01", side, Motion::about_point(part_of(palm, 0.3) * fore, elbow, new_elbow));
        set("lowerarm02", side, Motion::about_point(part_of(palm, 0.75) * fore, elbow, new_elbow));
        const Motion hand = Motion::about_point(palm * fore, wrist, new_wrist);
        for (const char *bone : { "wrist", "metacarpal", "finger" }) set(bone, side, hand);
        for (int finger = 0; finger < 5; ++finger) loosen(side, finger, hand);
    }

    /* The published hand is spread like a star: fingers closer together, and a little bent. */
    void loosen(char side, int finger, const Motion &hand) {
        static const char *const FINGERS[] = { "thumb", "index", "middle", "ring", "little" };
        const auto joint = [&](const std::string &name) { return at((name + "_*").c_str(), side); };
        const std::string name = FINGERS[finger];
        const V3 ahead = sub(joint("middle2"), joint("middle1"));
        const V3 own = sub(joint(name + "2"), joint(name + "1"));
        const V3 palm = mul(back_of_hand(side, ahead, sub(joint("index1"), joint("little1"))), -1);
        Quat q = part_of(between(own, ahead), finger ? CLOSER : THUMB_CLOSER);
        Motion before = hand;
        for (int part = 0; part < 3; ++part) {
            const std::string number = std::to_string(part + 1);
            const V3 pivot = joint(name + number);
            q = about(cross(own, palm), BENT[part] * RADIANS) * q;
            const Motion now = Motion::about_point(hand.q * q, pivot, before(pivot));
            set("finger" + std::to_string(finger + 1) + "-" + number, side, now);
            before = now;
        }
    }

    void leg(char side) {
        const double out = side == 'l' ? 1 : -1;
        const V3 hip = at("thigh_*", side), knee = at("knee_*", side), ankle = at("ankle_*", side);
        const V3 foot = v3(hip.x + out * STANCE, ankle.y, ankle.z);
        const Quat q = between(sub(ankle, hip), sub(foot, hip));
        const V3 new_ankle = add(hip, turn(q, sub(ankle, hip)));
        (void)knee;
        set("upperleg01", side, Motion::about_point(part_of(q, 0.5), hip, hip));
        for (const char *bone : { "upperleg02", "lowerleg" }) set(bone, side, Motion::about_point(q, hip, hip));
        for (const char *bone : { "foot", "toe" }) set(bone, side, Motion::about_point(Quat{}, ankle, new_ankle));
    }

private:
    V3 at(const char *joint, char side) const { return from_.joints[size_t(std::max(0, from_.find(with(joint, '*', side))))].pos; }

    void set(const std::string &begin, char side, const Motion &m) {
        const char end = side == 'l' ? 'L' : 'R';
        for (size_t i = 0; i < rig_.bones.size(); ++i)
            if (rig_.bones[i].compare(0, begin.size(), begin) == 0 && rig_.bones[i].back() == end) rig_.rest[i] = m;
    }

    /* About the forearm, until the back of the hand looks outward and up. */
    Quat palm_turn(char side, Quat fore, V3 along) const {
        const double out = side == 'l' ? 1 : -1;
        const V3 wrist = at("wrist_*", side), index = at("index1_*", side), little = at("little1_*", side);
        const V3 fingers = normalise(turn(fore, sub(at("middle1_*", side), wrist)));
        const V3 back = back_of_hand(side, fingers, turn(fore, sub(index, little))), axis = normalise(along);
        const V3 wanted = v3(-along.y * out, along.x * out, 0);      /* arms out along x: straight up */
        const auto flat = [&](V3 v) { return normalise(sub(v, mul(axis, dot(v, axis)))); };
        const V3 a = flat(back), b = flat(wanted);
        return about(axis, std::atan2(dot(cross(a, b), axis), dot(a, b)));
    }

    Rig &rig_;
    const Skeleton &from_;
};

void read_grips(const Pack &pack, Rig *out) {
    out->grips.resize(pack.points.size());
    for (const auto &bone : pack.bones) {
        const uint16_t index = uint16_t(out->bones.size());
        out->bones.push_back(bone.first);
        for (const Hold &h : bone.second) out->grips[h.vertex].bones.push_back({ index, h.weight });
    }
}

/* Joints go where the bone that turns about them goes. */
void place_joints(Rig &rig) {
    for (size_t j = 0; j < rig.skeleton.joints.size(); ++j) {
        size_t follow = j;
        if (rig.skeleton.joints[j].name.find("tip_") != std::string::npos || rig.skeleton.joints[j].name.compare(0, 5, "hand_") == 0)
            follow = size_t(rig.skeleton.joints[j].parent);
        for (size_t b = 0; b < rig.bones.size(); ++b)
            if (!rig.house[b].empty() && rig.house[b].back().first == follow && rig.house[b].back().second >= 0.5f) {
                rig.skeleton.joints[j].pos = rig.rest[b](rig.skeleton.joints[j].pos);
                break;
            }
    }
}

} // namespace

Grip mixed(const std::array<const Grip *, 3> &of, const std::array<float, 3> &share) {
    std::map<uint16_t, float> sum;
    for (size_t k = 0; k < 3; ++k)
        for (const auto &b : of[k]->bones) sum[b.first] += b.second * std::max(0.0f, share[k]);
    Grip out;
    for (const auto &s : sum) if (s.second > 0) out.bones.push_back(s);
    return out;
}

Motion Rig::motion(const Grip &grip) const {
    Mix mix;
    for (const auto &b : grip.bones) mix.add(rest[b.first], b.second);
    return mix.result();
}

Weights Rig::weights(const Grip &grip) const {
    std::vector<std::pair<float, uint8_t>> all;
    for (const auto &b : grip.bones)
        for (const auto &taker : house[b.first]) {
            const auto same = std::find_if(all.begin(), all.end(), [&](const auto &a) { return a.second == taker.first; });
            if (same != all.end()) same->first += b.second * taker.second;
            else all.push_back({ b.second * taker.second, taker.first });
        }
    std::sort(all.begin(), all.end(), [](const auto &a, const auto &b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    if (all.size() > 4) all.resize(4);
    float sum = 0;
    for (const auto &a : all) sum += a.first;
    Weights out;
    for (size_t i = 0; i < all.size() && sum > 0; ++i) { out.joint[i] = all[i].second; out.weight[i] = all[i].first / sum; }
    return out;
}

bool make_rig(const Pack &pack, const std::vector<V3> &points, Rig *out, std::string *err) {
    if (!make_joints(pack, points, &out->skeleton, err)) return false;
    read_grips(pack, out);
    for (const std::string &bone : out->bones) out->house.push_back(takers(bone, out->skeleton));
    const Skeleton published = out->skeleton;
    for (const Joint &j : published.joints) out->published.push_back(j.pos);
    RestPose rest(*out, published);
    for (char side : SIDES) { rest.arm(side); rest.leg(side); }
    place_joints(*out);
    return true;
}

} // namespace daihuman
