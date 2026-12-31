#include "spline_clip.hpp"

#include "../figure/spline.hpp"

namespace daimodel {

namespace {

const int kKeysPerSecond = 24;

struct Poses {
    std::vector<double> at;                         /* seconds, or 0..1 of a cycle */
    std::vector<std::vector<V3>> points;
    bool repeats = false;
};

dai_vec3 to_float(V3 p) { return { float(p.x), float(p.y), float(p.z) }; }

bool read_poses(const Json &spec, double duration, Poses &out, std::string *err) {
    const Json *cycle = spec.get("cycle"), *list = cycle ? cycle : spec.get("keys");
    out.repeats = cycle != nullptr;
    const char *want = "a \"spline\" needs \"cycle\" or \"keys\": [[at, [x,y,z], ...], ...], `at` rising within the clip, "
                       "the same number of points each time";
    if (!list || list->type != Json::ARRAY || !list->size()) return fail(err, want);
    const double end = out.repeats ? 1 : duration;
    for (size_t i = 0; i < list->size(); ++i) {
        const Json &pose = *list->at(i);
        if (pose.type != Json::ARRAY || pose.size() < 2 || pose.at(0)->type != Json::NUMBER) return fail(err, want);
        const double at = pose.at(0)->num();
        if (at < 0 || at > end || (out.repeats && at >= end) || (i && at <= out.at.back())) return fail(err, want);
        std::vector<V3> points;
        for (size_t k = 1; k < pose.size(); ++k) {
            const Json &p = *pose.at(k);
            if (p.type != Json::ARRAY || p.size() != 3) return fail(err, want);
            points.push_back(vector3(&p, v3(0, 0, 0)));
        }
        if (i && points.size() != out.points[0].size()) return fail(err, want);
        out.at.push_back(at);
        out.points.push_back(points);
    }
    return true;
}

/* The control points at a time, each on its own smooth curve through the poses. */
std::vector<dai_vec3> points_at(const Poses &poses, double t) {
    const int n = int(poses.at.size());
    const auto index = [&](int i) { return poses.repeats ? (i + n) % n : std::max(0, std::min(n - 1, i)); };
    const auto when = [&](int i) { return poses.at[index(i)] + (poses.repeats ? std::floor(double(i) / n) : 0); };
    int k = n - 1;
    while (k >= 0 && when(k) > t) --k;              /* -1: before the first */
    std::vector<dai_vec3> out;
    for (size_t p = 0; p < poses.points[0].size(); ++p) {
        const auto axis = [&](double V3::*c) {
            const auto value = [&](int i) { return poses.points[index(i)][p].*c; };
            return curve(value(k - 1), value(k), value(k + 1), value(k + 2),
                         when(k - 1), when(k), when(k + 1), when(k + 2), t);
        };
        out.push_back(to_float(v3(axis(&V3::x), axis(&V3::y), axis(&V3::z))));
    }
    return out;
}

std::vector<int> chain_of(const Skeleton &skeleton, const std::string &prefix) {
    std::vector<int> out;
    for (int joint; (joint = skeleton.find(prefix + std::to_string(out.size()))) >= 0;) out.push_back(joint);
    return out;
}

} // namespace

bool add_spline_tracks(const Json &spec, const Skeleton &skeleton, Clip &clip, std::string *err) {
    using namespace daifigure;
    const std::string prefix = text(spec, "spline");
    const std::vector<int> chain = chain_of(skeleton, prefix);
    if (chain.size() < 2) return fail(err, "clip " + clip.name + ": no chain " + prefix + "0, " + prefix + "1, ... for its spline");
    Poses poses;
    if (!read_poses(spec, clip.duration, poses, err)) return false;

    std::vector<dai_vec3> rest;
    std::vector<float> lengths;
    for (size_t i = 0; i + 1 < chain.size(); ++i) {
        rest.push_back(to_float(sub(skeleton.joints[chain[i + 1]].pos, skeleton.joints[chain[i]].pos)));
        lengths.push_back(daifigure::length(rest.back()));
    }
    std::vector<Track> tracks(rest.size());
    for (size_t i = 0; i < tracks.size(); ++i) tracks[i].joint = chain[i];
    const dai_vec3 root = to_float(skeleton.joints[chain[0]].pos);
    const int frames = std::max(2, int(std::ceil(clip.duration * kKeysPerSecond)));
    std::vector<dai_vec3> way;
    for (int f = 0; f <= frames; ++f) {
        const double u = double(f) / frames;
        lie_along(spline_through(root, unit(rest[0]), points_at(poses, poses.repeats ? u : u * clip.duration)), lengths, &way);
        /* Shortest turn from joint to joint: the skin never twists about the chain. */
        dai_quat above{ 0, 0, 0, 1 };
        for (size_t i = 0; i < tracks.size(); ++i) {
            const dai_quat q = normalised(daimath::qmul(turn_from_to(daimath::rotate(above, rest[i]), way[i]), above));
            const dai_quat own = normalised(daimath::qmul(daimath::conjugate(above), q));
            tracks[i].times.push_back(float(u * clip.duration));
            tracks[i].values.insert(tracks[i].values.end(), { own.x, own.y, own.z, own.w });
            above = q;
        }
    }
    clip.tracks.insert(clip.tracks.end(), tracks.begin(), tracks.end());
    return true;
}

} // namespace daimodel
