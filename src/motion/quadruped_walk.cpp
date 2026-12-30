// A lateral sequence walk: each foot stands for most of the cycle and leaves the
// floor a quarter cycle after the one before (hind, fore, other hind, other fore).
// Legs are solved in the plane of travel, where all their joints turn about one axis.
#include "quadruped_walk.hpp"

#include "quadruped_trunk.hpp"
#include "source.hpp"

#include <algorithm>

namespace daimotion {

namespace {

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
    V3     tip;              /* rest position of the paw */
    double across = 0;       /* how far the paw stands beside the top joint */
    double phase = 0;
    double fold = 0;         /* +1: the middle joint points backwards, -1: forwards */
    double curl = 0;         /* backward turn of the foot in the air, radians */
};

/* What one leg does at one moment. */
struct Step {
    double turn[3];          /* of its three parts from rest, in the plane of the leg */
    double lean = 0;         /* of that plane about the way of travel */
    bool   standing = false;
};

struct Gait {
    V3               forward, side;
    std::vector<Leg> legs;
    Footfall         steps;
    double           length = 0, stride = 0, lift = 0, cycle = 0, drop = 0;
};

Flat flat(const Gait &g, V3 p) { return { dot(p, g.forward), p.y }; }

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
    leg.tip = rig.nodes[leg.node[3]].pos;
    leg.across = dot(sub(leg.tip, rig.nodes[leg.node[0]].pos), g.side);
    const Flat a = leg.rest[1] - leg.rest[0], b = leg.rest[2] - leg.rest[1];
    const double bend = (a.f * b.y - a.y * b.f) / std::max(size(a) * size(b), 1e-12);
    leg.fold = std::fabs(bend) > kClearBend ? (bend > 0 ? 1 : -1) : fold;
    g.legs.push_back(leg);
    return true;
}

/* Where the tip should be, relative to rest; `curl` receives the turn of the foot. */
Flat foot_path(const Gait &g, const Leg &leg, double u, double *curl, bool *standing) {
    const double duty = g.steps.duty, past = u - leg.phase, part = past - std::floor(past);
    *standing = part < duty;
    if (*standing) {
        *curl = 0;
        return { g.stride * (0.5 - part / duty), 0 };
    }
    const double s = (part - duty) / (1 - duty), arc = std::sin(kPi * s);
    *curl = -leg.curl * arc;
    return { g.stride * (smooth_step(s) - 0.5), g.lift * arc };
}

/* The leg's two long bones have to span `to`, seen from the top joint in the
 * plane of the leg. The plane leans so that the paw keeps its place beside the
 * body although the top joint sways. */
Flat reach_for(const Gait &g, const Leg &leg, V3 top, double u, Step &step) {
    double curl = 0;
    const Flat path = foot_path(g, leg, u, &curl, &step.standing);
    const V3 d = sub(add(leg.tip, add(mul(g.forward, path.f), v3(0, path.y, 0))), top);
    const double side = dot(d, g.side), c = leg.across;
    const double down = -std::sqrt(std::max(side * side + d.y * d.y - c * c, 0.0));
    step.lean = std::atan2(down, c) - std::atan2(d.y, side);
    step.turn[2] = curl;
    return Flat{ dot(d, g.forward), down } - turned(leg.rest[3] - leg.rest[2], curl);
}

Step solve(const Gait &g, const Leg &leg, V3 top, double u) {
    Step out;
    const Flat to = reach_for(g, leg, top, u, out);
    const Flat a = leg.rest[1] - leg.rest[0], b = leg.rest[2] - leg.rest[1];
    const double la = size(a), lb = size(b);
    const double d = std::max(std::fabs(la - lb) + 1e-9, std::min(size(to), la + lb));
    const double open = std::acos(std::max(-1.0, std::min(1.0, (la * la + d * d - lb * lb) / (2 * la * d))));
    const double first = angle(to) - leg.fold * open;
    out.turn[0] = first - angle(a);
    out.turn[1] = angle(turned({ d, 0 }, angle(to)) - turned({ la, 0 }, first)) - angle(b);
    return out;
}

/* How much further than `drop` the body has to sink for every leg to reach at `u`. */
double missing_reach(const Gait &g, const Posture &posture, double u) {
    double missing = 0;
    for (const Leg &leg : g.legs) {
        Step step;
        const Flat to = reach_for(g, leg, posture.position(leg.node[0]), u, step);
        const double reach = kReach * (size(leg.rest[1] - leg.rest[0]) + size(leg.rest[2] - leg.rest[1]));
        missing = std::max(missing, -to.y - std::sqrt(std::max(reach * reach - to.f * to.f, 0.0)));
    }
    return missing;
}

double crouch(const Rig &rig, const Gait &g, const Trunk &trunk, size_t frames) {
    Posture posture(rig);
    double drop = 0;
    for (size_t i = 0; i < frames; ++i) {
        const double u = static_cast<double>(i) / (frames - 1);
        trunk.pose(u, 0, posture);
        posture.resolve();
        drop = std::max(drop, missing_reach(g, posture, u));
    }
    return drop;
}

bool open_gait(const Rig &rig, Gait &g) {
    V3 spine = sub(rig.at("upper_chest"), rig.at("hips"));
    spine.y = 0;
    g.forward = normalise(spine);
    g.side = cross(g.forward, v3(0, 1, 0));
    static const char *const hind[4] = { "thigh", "knee", "ankle", "toe" };
    static const char *const fore[4] = { "shoulder", "elbow", "wrist", "hand" };
    const double h = g.steps.hind_left, f = g.steps.fore_left;
    if (!add_leg(rig, hind, "_l", h, -1, 0.5, g) || !add_leg(rig, fore, "_l", f, 1, 0.8, g) ||
        !add_leg(rig, hind, "_r", h + 0.5, -1, 0.5, g) || !add_leg(rig, fore, "_r", f + 0.5, 1, 0.8, g))
        return false;
    g.length = 1e30;
    for (const Leg &leg : g.legs) g.length = std::min(g.length, leg.rest[0].y - leg.rest[3].y);
    if (g.length <= 0) return false;
    g.stride = kStride * g.length;
    g.lift = kLift * g.length;
    g.cycle = kCycle * std::sqrt(g.length / kGravity);
    return true;
}

void pose_leg(const Gait &g, const Leg &leg, const Step &step, Posture &posture) {
    const Quat lean = axis_angle(g.forward, step.lean);
    for (int i = 0; i < 3; ++i) posture.turn(leg.node[i], lean * axis_angle(g.side, step.turn[i]));
    /* the paw stays flat on the floor whatever the leg above leans */
    posture.turn(leg.node[3], axis_angle(g.side, step.turn[2]));
}

/* One key per node and frame. */
struct Keys {
    std::vector<NodeTrack> turns, moves;

    void add(const Posture &posture, const std::vector<int> &turned, const std::vector<int> &moved, double time) {
        turns.resize(turned.size());
        moves.resize(moved.size());
        for (size_t i = 0; i < turned.size(); ++i) posture.key_rotation(turned[i], time, turns[i]);
        for (size_t i = 0; i < moved.size(); ++i) posture.key_translation(moved[i], time, moves[i]);
    }
};

struct Plant {
    V3   at;
    bool standing = false;
};

void measure(const Gait &g, const Leg &leg, const Step &step, const Posture &posture, double speed, bool first,
             Plant &plant, Quality &quality) {
    const V3 at = posture.position(leg.node[3]);
    if (!first && step.standing && plant.standing) {
        V3 moved = add(sub(at, plant.at), mul(g.forward, speed / kFps));
        moved.y = 0;
        quality.slide_cm = std::max(quality.slide_cm, 100 * length(moved));
    }
    quality.sink_cm = std::max(quality.sink_cm, 100 * (leg.tip.y - at.y));
    plant = { at, step.standing };
}

void animate(const Rig &rig, const Gait &g, const Trunk &trunk, size_t frames, double speed, Retargeted &out) {
    std::vector<int> turned = trunk.turned();
    for (const Leg &leg : g.legs) turned.insert(turned.end(), leg.node, leg.node + 4);
    Posture posture(rig);
    Keys keys;
    std::vector<Plant> plants(g.legs.size());
    const int hips = rig.node("hips");
    for (size_t i = 0; i < frames; ++i) {
        const double u = static_cast<double>(i) / (frames - 1), time = i / kFps;
        trunk.pose(u, g.drop, posture);
        posture.resolve();
        std::vector<Step> steps;
        for (const Leg &leg : g.legs) {
            steps.push_back(solve(g, leg, posture.position(leg.node[0]), u));
            pose_leg(g, leg, steps.back(), posture);
        }
        posture.resolve();
        for (size_t l = 0; l < g.legs.size(); ++l)
            measure(g, g.legs[l], steps[l], posture, speed, i == 0, plants[l], out.quality);
        out.path.push_back(sub(posture.position(hips), rig.nodes[hips].pos));
        keys.add(posture, turned, trunk.moved(), time);
    }
    out.tracks = keys.moves;
    out.tracks.insert(out.tracks.end(), keys.turns.begin(), keys.turns.end());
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
    const double speed = g.stride / (g.steps.duty * g.cycle);
    out.speed_x = speed * g.forward.x;
    out.speed_z = speed * g.forward.z;
    const Trunk trunk(rig, g.forward, g.length, g.steps);
    g.drop = crouch(rig, g, trunk, frames);
    animate(rig, g, trunk, frames, speed, out);
    return true;
}

} // namespace daimotion
