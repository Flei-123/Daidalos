#include "clips.hpp"

#include "curve.hpp"
#include "spline_clip.hpp"
#include "../motion/model_clip.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const double kTau = 6.28318530717958647692;
const int kKeysPerSecond = 24;

using Quat = std::array<double, 4>;   /* x y z w */

Quat mul_quat(const Quat &a, const Quat &b) {
    return { a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
             a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
             a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
             a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2] };
}

Quat axis_angle(V3 axis, double deg) {
    const double half = deg * kTau / 720.0, s = std::sin(half);
    const V3 a = normalise(axis);
    return { a.x * s, a.y * s, a.z * s, std::cos(half) };
}

/* Same order as rotate_euler: x first, then y, then z. */
Quat from_euler(V3 deg) {
    return mul_quat(axis_angle(v3(0, 0, 1), deg.z),
                    mul_quat(axis_angle(v3(0, 1, 0), deg.y), axis_angle(v3(1, 0, 0), deg.x)));
}

struct Wave {
    V3     axis;
    double amount, phase, bias, harmonic;
    double at(double u) const { return bias + amount * std::sin(kTau * (harmonic * u + phase)); }
};

std::vector<Wave> read_waves(const Json *j, const char *amount_key) {
    std::vector<Wave> out;
    if (!j) return out;
    const size_t n = j->type == Json::ARRAY ? j->size() : 1;
    for (size_t i = 0; i < n; ++i) {
        const Json &w = j->type == Json::ARRAY ? *j->at(i) : *j;
        out.push_back({ vector3(w, "axis", v3(0, 0, 1)), number(w, amount_key, 0), number(w, "phase", 0),
                        number(w, "bias", 0), number(w, "harmonic", 1) });
    }
    return out;
}

/* Poses [u, x, y, z] that repeat: at `u` (any number) on a smooth curve
 * through them, from the last one back to the first. */
V3 pose_at(const Json &poses, double u) {
    const int n = static_cast<int>(poses.size());
    u -= std::floor(u);
    const auto pose = [&](int i) { return poses.at((i + n) % n); };
    const auto when = [&](int i) { return pose(i)->at(0)->num() + std::floor(double(i) / n); };
    int k = n - 1;
    while (k >= 0 && when(k) > u) --k;       /* -1: before the first, after the last */
    const auto component = [&](int c) {
        const auto value = [&](int i) { return pose(i)->at(c)->num(); };
        return curve(value(k - 1), value(k), value(k + 1), value(k + 2),
                     when(k - 1), when(k), when(k + 1), when(k + 2), u);
    };
    return v3(component(1), component(2), component(3));
}

bool check_poses(const Json &poses, std::string *err) {
    double last = -1;
    for (size_t i = 0; i < poses.size(); ++i) {
        const Json &p = *poses.at(i);
        const double at = p.size() == 4 ? p.at(0)->num() : -1;
        if (at < 0 || at >= 1 || at <= last) return fail(err, "a \"cycle\" is a list of [u, x, y, z], u rising from 0 to below 1");
        last = at;
    }
    return poses.size() >= 2 || fail(err, "a \"cycle\" needs at least two poses");
}

/* Which half of a pair a track is for: the mirror image across x = 0, and how
 * far ahead in the cycle it runs. */
struct Half { double side = 1, ahead = 0; };

void push_key(Track &t, double time, const Quat &q) {
    t.times.push_back(static_cast<float>(time));
    for (double c : q) t.values.push_back(static_cast<float>(c));
}

void push_key(Track &t, double time, V3 p) {
    t.times.push_back(static_cast<float>(time));
    t.values.insert(t.values.end(), { float(p.x), float(p.y), float(p.z) });
}

/* "move" is one wave, a list of waves, or an object with poses in metres:
 * { "cycle": ... } for what repeats, { "keys": ... } for what happens once. */
const Json *poses_of(const Json *move, const char *kind) {
    return move && move->type == Json::OBJECT ? move->get(kind) : nullptr;
}

Track rotation_track(const Json &spec, int joint, double duration, Half half) {
    const double side = half.side;
    Track t;
    t.joint = joint;
    const Json *keys = spec.get("keys");
    for (size_t i = 0; keys && i < keys->size(); ++i) {
        const Json &k = *keys->at(i);
        if (k.size() != 4) continue;
        const V3 deg = v3(k.at(1)->num(), k.at(2)->num() * side, k.at(3)->num() * side);
        push_key(t, k.at(0)->num(), from_euler(deg));
    }
    const std::vector<Wave> waves = read_waves(spec.get("wave"), "degrees");
    const Json *poses = spec.get("cycle");
    if (keys || (waves.empty() && !poses)) return t;
    const int n = std::max(2, static_cast<int>(std::ceil(duration * kKeysPerSecond)));
    for (int i = 0; i <= n; ++i) {
        const double u = static_cast<double>(i) / n;
        const V3 deg = poses ? pose_at(*poses, u + half.ahead) : v3(0, 0, 0);
        Quat q = from_euler(v3(deg.x, deg.y * side, deg.z * side));
        for (const Wave &w : waves)
            q = mul_quat(axis_angle(v3(w.axis.x, w.axis.y * side, w.axis.z * side), w.at(u + half.ahead)), q);
        push_key(t, u * duration, q);
    }
    return t;
}

Track move_track(const Json &spec, const Skeleton &sk, int joint, double duration, Half half) {
    Track t;
    t.joint = joint;
    t.rotation = false;
    const Joint &j = sk.joints[joint];
    const V3 rest = j.parent >= 0 ? sub(j.pos, sk.joints[j.parent].pos) : j.pos;
    const Json *keys = poses_of(spec.get("move"), "keys"), *poses = poses_of(spec.get("move"), "cycle");
    for (size_t i = 0; keys && i < keys->size(); ++i) {
        const Json &k = *keys->at(i);
        if (k.size() == 4) push_key(t, k.at(0)->num(), add(rest, v3(k.at(1)->num() * half.side, k.at(2)->num(), k.at(3)->num())));
    }
    if (keys) return t;
    const std::vector<Wave> waves = poses ? std::vector<Wave>() : read_waves(spec.get("move"), "metres");
    if (waves.empty() && !poses) return t;
    const int n = std::max(2, static_cast<int>(std::ceil(duration * kKeysPerSecond)));
    for (int i = 0; i <= n; ++i) {
        const double u = static_cast<double>(i) / n;
        const V3 off = poses ? pose_at(*poses, u + half.ahead) : v3(0, 0, 0);
        V3 p = add(rest, v3(off.x * half.side, off.y, off.z));
        for (const Wave &w : waves)
            p = add(p, mul(v3(w.axis.x * half.side, w.axis.y, w.axis.z), w.at(u + half.ahead)));
        push_key(t, u * duration, p);
    }
    return t;
}

bool has_track_for(const Json &tracks, const std::string &joint) {
    for (size_t i = 0; i < tracks.size(); ++i)
        if (text(*tracks.at(i), "joint") == joint) return true;
    return false;
}

void add_tracks(const Json &spec, const Skeleton &sk, int joint, Half half, Clip &clip) {
    Track r = rotation_track(spec, joint, clip.duration, half);
    if (!r.times.empty()) clip.tracks.push_back(r);
    Track m = move_track(spec, sk, joint, clip.duration, half);
    if (!m.times.empty()) clip.tracks.push_back(m);
}

/* { "face": "jawOpen", "keys": [[seconds, 0..1], ...] } */
bool read_face_track(const Json &spec, Clip &clip, std::string *err) {
    FaceTrack t;
    t.shape = text(spec, "face");
    const Json *keys = spec.get("keys");
    for (size_t i = 0; keys && i < keys->size(); ++i) {
        const Json &k = *keys->at(i);
        if (k.size() != 2 || (!t.times.empty() && k.at(0)->num() <= t.times.back())) break;
        t.times.push_back(float(k.at(0)->num()));
        t.values.push_back(float(k.at(1)->num()));
    }
    if (t.times.empty() || t.times.size() != keys->size())
        return fail(err, "clip " + clip.name + ": the keys of " + t.shape + " are a list of [seconds, 0..1], seconds rising");
    clip.faces.push_back(t);
    return true;
}

bool read_clip(const Json &j, const Skeleton &sk, double floor, Clip &clip, std::string *err) {
    clip.name = text(j, "name", "clip");
    if (j.get("motion")) return daimotion::model_clip(j, sk, floor, clip, err);
    clip.duration = number(j, "duration", 1);
    if (clip.duration <= 0) return fail(err, "clip " + clip.name + ": duration must be positive");
    const Json *tracks = j.get("tracks");
    if (!tracks || !tracks->size()) return fail(err, "clip " + clip.name + " has no tracks");
    const Half twin_half{ -1, number(j, "twin_phase", 0) };
    for (size_t i = 0; i < tracks->size(); ++i) {
        const Json &spec = *tracks->at(i);
        if (spec.get("face")) {
            if (!read_face_track(spec, clip, err)) return false;
            continue;
        }
        if (spec.get("spline")) {
            if (!add_spline_tracks(spec, sk, clip, err)) return false;
            continue;
        }
        for (const Json *poses : { spec.get("cycle"), poses_of(spec.get("move"), "cycle") })
            if (poses && !check_poses(*poses, err)) return false;
        const std::string name = text(spec, "joint");
        const int joint = sk.find(name);
        if (joint < 0) return fail(err, "clip " + clip.name + ": unknown joint " + name);
        add_tracks(spec, sk, joint, Half(), clip);
        // a track on the right side is meant for that side alone
        const std::string twin = is_left(name) ? mirrored_name(name) : name;
        if (!flag(j, "mirror", true) || twin == name || has_track_for(*tracks, twin)) continue;
        const int other = sk.find(twin);
        if (other >= 0) add_tracks(spec, sk, other, twin_half, clip);
    }
    return true;
}

} // namespace

bool read_clips(const Json *list, const Skeleton &skeleton, double floor, std::vector<Clip> &out, std::string *err) {
    for (size_t i = 0; list && i < list->size(); ++i) {
        Clip c;
        if (!read_clip(*list->at(i), skeleton, floor, c, err)) return false;
        out.push_back(c);
    }
    return true;
}

} // namespace daimodel
