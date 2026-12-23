#include "clips.hpp"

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

void push_key(Track &t, double time, const Quat &q) {
    t.times.push_back(static_cast<float>(time));
    for (double c : q) t.values.push_back(static_cast<float>(c));
}

void push_key(Track &t, double time, V3 p) {
    t.times.push_back(static_cast<float>(time));
    t.values.insert(t.values.end(), { float(p.x), float(p.y), float(p.z) });
}

/* `side` is +1, or -1 to produce the mirror image across x = 0. */
Track rotation_track(const Json &spec, int joint, double duration, double side) {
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
    if (keys || waves.empty()) return t;
    const int n = std::max(2, static_cast<int>(std::ceil(duration * kKeysPerSecond)));
    for (int i = 0; i <= n; ++i) {
        const double u = static_cast<double>(i) / n;
        Quat q = { 0, 0, 0, 1 };
        for (const Wave &w : waves)
            q = mul_quat(axis_angle(v3(w.axis.x, w.axis.y * side, w.axis.z * side), w.at(u)), q);
        push_key(t, u * duration, q);
    }
    return t;
}

Track move_track(const Json &spec, const Skeleton &sk, int joint, double duration, double side) {
    Track t;
    t.joint = joint;
    t.rotation = false;
    const Joint &j = sk.joints[joint];
    const V3 rest = j.parent >= 0 ? sub(j.pos, sk.joints[j.parent].pos) : j.pos;
    const std::vector<Wave> waves = read_waves(spec.get("move"), "metres");
    if (waves.empty()) return t;
    const int n = std::max(2, static_cast<int>(std::ceil(duration * kKeysPerSecond)));
    for (int i = 0; i <= n; ++i) {
        const double u = static_cast<double>(i) / n;
        V3 p = rest;
        for (const Wave &w : waves)
            p = add(p, mul(v3(w.axis.x * side, w.axis.y, w.axis.z), w.at(u)));
        push_key(t, u * duration, p);
    }
    return t;
}

bool has_track_for(const Json &tracks, const std::string &joint) {
    for (size_t i = 0; i < tracks.size(); ++i)
        if (text(*tracks.at(i), "joint") == joint) return true;
    return false;
}

void add_tracks(const Json &spec, const Skeleton &sk, int joint, double side, Clip &clip) {
    Track r = rotation_track(spec, joint, clip.duration, side);
    if (!r.times.empty()) clip.tracks.push_back(r);
    Track m = move_track(spec, sk, joint, clip.duration, side);
    if (!m.times.empty()) clip.tracks.push_back(m);
}

bool read_clip(const Json &j, const Skeleton &sk, Clip &clip, std::string *err) {
    clip.name = text(j, "name", "clip");
    clip.duration = number(j, "duration", 1);
    if (clip.duration <= 0) return fail(err, "clip " + clip.name + ": duration must be positive");
    const Json *tracks = j.get("tracks");
    if (!tracks || !tracks->size()) return fail(err, "clip " + clip.name + " has no tracks");
    for (size_t i = 0; i < tracks->size(); ++i) {
        const Json &spec = *tracks->at(i);
        const std::string name = text(spec, "joint");
        const int joint = sk.find(name);
        if (joint < 0) return fail(err, "clip " + clip.name + ": unknown joint " + name);
        add_tracks(spec, sk, joint, 1.0, clip);
        const std::string twin = mirrored_name(name);
        if (!flag(j, "mirror", true) || twin == name || has_track_for(*tracks, twin)) continue;
        const int other = sk.find(twin);
        if (other >= 0) add_tracks(spec, sk, other, -1.0, clip);
    }
    return true;
}

} // namespace

bool read_clips(const Json *list, const Skeleton &skeleton, std::vector<Clip> &out, std::string *err) {
    for (size_t i = 0; list && i < list->size(); ++i) {
        Clip c;
        if (!read_clip(*list->at(i), skeleton, c, err)) return false;
        out.push_back(c);
    }
    return true;
}

} // namespace daimodel
