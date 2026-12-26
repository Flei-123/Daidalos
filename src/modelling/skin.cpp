#include "skin.hpp"

#include "bvh.hpp"
#include "path.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

/* A bone turns with the joint it starts at. */
struct Bone {
    int    joint;
    V3     a, b;
    double ra, rb;
};

std::vector<Bone> bones_of(const Skeleton &sk, const std::vector<int> &allowed) {
    std::vector<Bone> out;
    for (size_t i = 0; i < sk.joints.size(); ++i) {
        const Joint &child = sk.joints[i];
        if (child.parent < 0) continue;
        if (!allowed.empty() && std::find(allowed.begin(), allowed.end(), child.parent) == allowed.end()) continue;
        const Joint &parent = sk.joints[child.parent];
        out.push_back({ child.parent, parent.pos, child.pos, parent.radius, child.radius });
    }
    return out;
}

/* Distance to the bone's surface relative to its thickness: a thin neck does
 * not claim the skin of the thick chest beside it. */
double influence(const Bone &bone, V3 p) {
    const V3 ab = sub(bone.b, bone.a);
    const double l2 = dot(ab, ab);
    const double t = l2 > 0 ? std::max(0.0, std::min(1.0, dot(sub(p, bone.a), ab) / l2)) : 0;
    const double radius = bone.ra + (bone.rb - bone.ra) * t;
    const double d = length(sub(p, add(bone.a, mul(ab, t)))) / std::max(radius, 0.02);
    const double d2 = d * d + 0.05;
    return 1.0 / (d2 * d2 * d2);
}

/* Averages each vertex with its neighbours, matched by position so that UV or
 * crease seams do not tear when a joint bends. */
void smooth_weights(TriMesh &m, int rounds) {
    const TriMesh welded = weld(m, 1e-5);
    std::vector<std::vector<uint32_t>> near(welded.pos.size());
    for (size_t t = 0; t < welded.idx.size(); t += 3)
        for (int k = 0; k < 3; ++k) {
            const uint32_t a = welded.idx[t + k], b = welded.idx[t + (k + 1) % 3];
            near[a].push_back(b);
            near[b].push_back(a);
        }
    std::vector<Weights> current = welded.skin;
    for (int round = 0; round < rounds; ++round) {
        std::vector<Weights> next = current;
        for (size_t v = 0; v < current.size(); ++v) {
            std::vector<int> joint;
            std::vector<double> weight;
            auto take = [&](const Weights &w, double share) {
                for (int k = 0; k < 4; ++k) { joint.push_back(w.joint[k]); weight.push_back(w.weight[k] * share); }
            };
            take(current[v], 1.0);
            for (uint32_t n : near[v]) take(current[n], 1.0 / near[v].size());
            next[v] = pick_weights(joint.data(), weight.data(), joint.size());
        }
        current.swap(next);
    }
    /* welded vertices are a subset in first use order: find each original */
    std::vector<std::pair<std::array<long long, 3>, uint32_t>> keys;
    auto key = [](V3 p) {
        return std::array<long long, 3>{ std::llround(p.x * 1e5), std::llround(p.y * 1e5), std::llround(p.z * 1e5) };
    };
    for (uint32_t i = 0; i < welded.pos.size(); ++i) keys.emplace_back(key(welded.pos[i]), i);
    std::sort(keys.begin(), keys.end());
    for (size_t i = 0; i < m.pos.size(); ++i) {
        const auto k = key(m.pos[i]);
        auto found = std::lower_bound(keys.begin(), keys.end(), std::make_pair(k, 0u));
        if (found != keys.end() && found->first == k) m.skin[i] = current[found->second];
    }
}

} // namespace

void bind_skin(TriMesh &m, const Skeleton &skeleton, const std::vector<int> &allowed, int soften) {
    const std::vector<Bone> bones = bones_of(skeleton, allowed);
    if (bones.empty()) {
        bind_rigid(m, allowed.empty() ? 0 : allowed.front());
        return;
    }
    m.skin.assign(m.pos.size(), Weights{});
    std::vector<int> joint(bones.size());
    std::vector<double> weight(bones.size());
    for (size_t v = 0; v < m.pos.size(); ++v) {
        for (size_t b = 0; b < bones.size(); ++b) {
            joint[b] = bones[b].joint;
            weight[b] = influence(bones[b], m.pos[v]);
        }
        /* one entry per joint (its strongest bone), else a joint with many
         * children would outvote its neighbours */
        for (size_t b = 0; b < bones.size(); ++b)
            for (size_t o = 0; o < b; ++o)
                if (joint[o] == joint[b]) {
                    weight[o] = std::max(weight[o], weight[b]);
                    weight[b] = 0;
                    break;
                }
        m.skin[v] = pick_weights(joint.data(), weight.data(), bones.size());
    }
    smooth_weights(m, soften);
}

void bind_rigid(TriMesh &m, int joint) {
    Weights w;
    w.joint[0] = static_cast<uint8_t>(joint);
    w.weight[0] = 1;
    m.skin.assign(m.pos.size(), w);
}

void follow_skin(TriMesh &m, const TriMesh &leader, double reach) {
    if (leader.empty() || leader.skin.empty() || m.skin.empty()) return;
    const Bvh surface(leader);
    for (size_t i = 0; i < m.pos.size(); ++i) {
        Hit hit;
        if (!surface.closest(m.pos[i], reach, &hit)) continue;
        const uint32_t *corner = &leader.idx[size_t(hit.triangle) * 3];
        const Weights edge = blend_weights(leader.skin[corner[0]], leader.skin[corner[1]],
                                           hit.v < 1 ? hit.u / (1 - hit.v) : 0);
        const Weights there = blend_weights(edge, leader.skin[corner[2]], hit.v);
        const double fade = std::max(0.0, std::min(1.0, 2 * hit.t / reach - 1));    /* full over the first half */
        m.skin[i] = blend_weights(there, m.skin[i], fade * fade * (3 - 2 * fade));
    }
}

void stiffen_bodies(TriMesh &m) {
    if (m.skin.empty()) return;
    std::vector<uint32_t> first(m.pos.size());
    for (uint32_t i = 0; i < first.size(); ++i) first[i] = i;
    const auto first_of = [&](uint32_t v) {
        while (first[v] != v) v = first[v] = first[first[v]];
        return v;
    };
    for (size_t i = 0; i < m.idx.size(); ++i) {
        const uint32_t a = first_of(m.idx[i]), b = first_of(m.idx[i - i % 3]);
        first[std::max(a, b)] = std::min(a, b);
    }
    for (uint32_t i = 0; i < first.size(); ++i) m.skin[i] = m.skin[first_of(i)];
}

} // namespace daimodel
