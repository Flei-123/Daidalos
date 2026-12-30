// A lateral sequence walk: each foot stands for most of the cycle and leaves the
// floor a quarter cycle after the one before (hind, fore, other hind, other fore).
// Legs are solved in the plane of travel, where all their joints turn about one axis.
#include "quadruped_walk.hpp"

#include "source.hpp"

#include <algorithm>

namespace daimotion {

namespace {

const double kDuty = 0.65;        /* share of the cycle a foot stands */
const double kStride = 0.5;       /* floor covered while standing, in leg lengths */
const double kLift = 0.12;        /* height of a swinging foot, in leg lengths */
const double kCycle = 3.5;        /* cycle = this * sqrt(leg / gravity), as animals of any size walk */
const double kGravity = 9.81;
const double kReach = 0.995;      /* never quite straight: the knee would snap */
const double kClearBend = 0.15;   /* sine of a rest bend that shows which way a joint folds */

/* f along the way of travel, y up. */
struct Flat { double f = 0, y = 0; };
Flat operator+(Flat a, Flat b) { return { a.f + b.f, a.y + b.y }; }
Flat operator-(Flat a, Flat b) { return { a.f - b.f, a.y - b.y }; }
double size(Flat a) { return std::sqrt(a.f * a.f + a.y * a.y); }
double angle(Flat a) { return std::atan2(a.y, a.f); }
Flat turned(Flat a, double r) { return { a.f * std::cos(r) - a.y * std::sin(r), a.f * std::sin(r) + a.y * std::cos(r) }; }

struct Leg {
    int    node[4];          /* top, middle, lower, tip */
    Flat   rest[4];
    double phase = 0;
    double fold = 0;         /* +1: the middle joint points backwards, -1: forwards */
    double curl = 0;         /* backward turn of the foot in the air, radians */
};

/* What one leg does at one moment: the turn of its three parts from rest. */
struct Step {
    double turn[3];
    Flat   tip;              /* where the joint turns really put the tip */
    bool   standing = false;
};

struct Gait {
    V3               forward;
    std::vector<Leg> legs;
    double           stride = 0, lift = 0, cycle = 0, drop = 0;
};

Flat flat(const Gait &g, V3 p) { return { dot(p, g.forward), p.y }; }

/* By name: the paw at the end of a leg is no house joint. */
int node_named(const Rig &rig, const std::string &name) {
    for (size_t i = 0; i < rig.nodes.size(); ++i)
        if (rig.nodes[i].name == name) return static_cast<int>(i);
    return -1;
}

bool add_leg(const Rig &rig, const char *const names[4], const char *side, double phase, double fold, double curl,
             Gait &g) {
    Leg leg;
    leg.phase = phase;
    leg.curl = curl;
    for (int i = 0; i < 4; ++i) {
        leg.node[i] = node_named(rig, std::string(names[i]) + side);
        if (leg.node[i] < 0) return false;
        leg.rest[i] = flat(g, rig.nodes[leg.node[i]].pos);
    }
    const Flat a = leg.rest[1] - leg.rest[0], b = leg.rest[2] - leg.rest[1];
    const double bend = (a.f * b.y - a.y * b.f) / std::max(size(a) * size(b), 1e-12);
    leg.fold = std::fabs(bend) > kClearBend ? (bend > 0 ? 1 : -1) : fold;
    g.legs.push_back(leg);
    return true;
}

/* Where the tip should be, relative to rest; `curl` receives the turn of the foot. */
Flat foot_path(const Gait &g, const Leg &leg, double time, double *curl, bool *standing) {
    const double u = time / g.cycle - leg.phase, part = u - std::floor(u);
    *standing = part < kDuty;
    if (*standing) {
        *curl = 0;
        return { g.stride * (0.5 - part / kDuty), 0 };
    }
    const double s = (part - kDuty) / (1 - kDuty), arc = std::sin(kPi * s);
    *curl = -leg.curl * arc;
    return { g.stride * (smooth_step(s) - 0.5), g.lift * arc };
}

Step solve(const Gait &g, const Leg &leg, double time) {
    Step out;
    double curl = 0;
    const Flat tip = leg.rest[3] + foot_path(g, leg, time, &curl, &out.standing);
    const Flat top = leg.rest[0] - Flat{ 0, g.drop };
    const Flat a = leg.rest[1] - leg.rest[0], b = leg.rest[2] - leg.rest[1];
    const Flat foot = turned(leg.rest[3] - leg.rest[2], curl);
    const Flat to = tip - foot - top;
    const double la = size(a), lb = size(b);
    const double d = std::max(std::fabs(la - lb) + 1e-9, std::min(size(to), la + lb));
    const double open = std::acos(std::max(-1.0, std::min(1.0, (la * la + d * d - lb * lb) / (2 * la * d))));
    const double first = angle(to) - leg.fold * open;
    const Flat middle = top + turned({ la, 0 }, first);
    const Flat lower = top + turned({ d, 0 }, angle(to));
    out.turn[0] = first - angle(a);
    out.turn[1] = angle(lower - middle) - angle(b);
    out.turn[2] = curl;
    out.tip = middle + turned(b, out.turn[1]) + foot;
    return out;
}

/* How far the trunk has to sink so that every leg reaches both ends of its stride. */
double crouch(const Gait &g) {
    double drop = 0;
    for (const Leg &leg : g.legs) {
        const double reach = kReach * (size(leg.rest[1] - leg.rest[0]) + size(leg.rest[2] - leg.rest[1]));
        for (double end : { -0.5, 0.5 }) {
            const double across = leg.rest[2].f + end * g.stride - leg.rest[0].f;
            const double down = std::sqrt(std::max(reach * reach - across * across, 0.0));
            drop = std::max(drop, leg.rest[0].y - leg.rest[2].y - down);
        }
    }
    return drop;
}

bool open_gait(const Rig &rig, Gait &g) {
    V3 spine = sub(rig.at("upper_chest"), rig.at("hips"));
    spine.y = 0;
    g.forward = normalise(spine);
    static const char *const hind[4] = { "thigh", "knee", "ankle", "toe" };
    static const char *const fore[4] = { "shoulder", "elbow", "wrist", "hand" };
    if (!add_leg(rig, hind, "_l", 0.0, -1, 0.5, g) || !add_leg(rig, fore, "_l", 0.25, 1, 0.8, g) ||
        !add_leg(rig, hind, "_r", 0.5, -1, 0.5, g) || !add_leg(rig, fore, "_r", 0.75, 1, 0.8, g))
        return false;
    double length = 1e30;
    for (const Leg &leg : g.legs) length = std::min(length, leg.rest[0].y - leg.rest[3].y);
    if (length <= 0) return false;
    g.stride = kStride * length;
    g.lift = kLift * length;
    g.cycle = kCycle * std::sqrt(length / kGravity);
    g.drop = crouch(g);
    return true;
}

/* Turns the model space turn of one node into its local rotation key. */
void key(const Rig &rig, int node, const Quat &turn, const Quat &parent_turn, double time, NodeTrack &track) {
    const RigNode &n = rig.nodes[node];
    const Quat parent = n.parent < 0 ? Quat{} : parent_turn * rig.nodes[n.parent].rot;
    const Quat q = normalised(conj(parent) * (turn * n.rot));
    track.node = node;
    track.times.push_back(static_cast<float>(time));
    for (double v : { q.x, q.y, q.z, q.w }) track.values.push_back(static_cast<float>(v));
}

void key_leg(const Rig &rig, const Gait &g, const Leg &leg, const Step &step, double time, NodeTrack *tracks) {
    const V3 axis = cross(g.forward, v3(0, 1, 0));
    Quat above;
    for (int i = 0; i < 4; ++i) {
        const Quat turn = axis_angle(axis, step.turn[std::min(i, 2)]);
        key(rig, leg.node[i], turn, above, time, tracks[i]);
        above = turn;
    }
}

void key_hips(const Rig &rig, double drop, double time, NodeTrack &track) {
    const int hips = rig.node("hips"), above = rig.nodes[hips].parent;
    V3 at = sub(rig.nodes[hips].pos, v3(0, drop, 0));
    if (above >= 0) at = rotate(conj(rig.nodes[above].rot), sub(at, rig.nodes[above].pos));
    at = mul(at, 1 / rig.nodes[hips].scale);
    track.node = hips;
    track.rotation = false;
    track.times.push_back(static_cast<float>(time));
    for (double v : { at.x, at.y, at.z }) track.values.push_back(static_cast<float>(v));
}

} // namespace

bool is_four_legged(const Rig &rig) {
    if (node_named(rig, "hand_l") < 0 || rig.node("upper_chest") < 0) return false;
    const V3 spine = sub(rig.at("upper_chest"), rig.at("hips"));
    return std::sqrt(spine.x * spine.x + spine.z * spine.z) > 1.2 * std::fabs(spine.y);
}

bool quadruped_walk(const Rig &rig, Retargeted &out, std::string *err) {
    Gait g;
    if (!open_gait(rig, g)) { *err = "the figure needs four legs of four joints standing on the floor"; return false; }
    const size_t frames = static_cast<size_t>(std::lround(g.cycle * kFps)) + 1;
    out = Retargeted();
    out.loop = true;
    out.duration = (frames - 1) / kFps;
    g.cycle = out.duration;   /* whole frames: the last key is the first again */
    const double speed = g.stride / (kDuty * g.cycle);
    out.speed_x = speed * g.forward.x;
    out.speed_z = speed * g.forward.z;
    NodeTrack hips, legs[4][4];
    std::vector<Step> before(g.legs.size());
    for (size_t i = 0; i < frames; ++i) {
        const double time = i / kFps;
        key_hips(rig, g.drop, time, hips);
        out.path.push_back(v3(0, -g.drop, 0));
        for (size_t l = 0; l < g.legs.size(); ++l) {
            const Step step = solve(g, g.legs[l], time);
            key_leg(rig, g, g.legs[l], step, time, legs[l]);
            if (i && step.standing && before[l].standing)
                out.quality.slide_cm = std::max(out.quality.slide_cm,
                                                100 * std::fabs(step.tip.f + speed / kFps - before[l].tip.f));
            out.quality.sink_cm = std::max(out.quality.sink_cm, 100 * (g.legs[l].rest[3].y - step.tip.y));
            before[l] = step;
        }
    }
    out.tracks.push_back(hips);
    for (const auto &leg : legs)
        for (const NodeTrack &track : leg) out.tracks.push_back(track);
    return true;
}

} // namespace daimotion
