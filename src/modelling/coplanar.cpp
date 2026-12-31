#include "coplanar.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <tuple>

namespace daimodel {
namespace {

// Closer than this a depth buffer cannot tell two faces apart.
const double SAME_PLANE = 0.001;
// How far below the winner a face is put: unseen, yet enough from 30 m.
const double SUNK = 0.0008;
const double LEAST_OVERLAP = 2e-5;         /* m2: less is an edge touching */

struct Face {
    V3     corner[3], normal;
    V3     lo, hi;
    size_t mesh = 0, group = 0, triangle = 0;
};

double along(const V3 &p, int axis) { return axis == 0 ? p.x : axis == 1 ? p.y : p.z; }

Face face_of(const TriMesh &m, size_t t) {
    Face f;
    for (int k = 0; k < 3; ++k) f.corner[k] = m.pos[m.idx[t * 3 + k]];
    f.normal = cross(sub(f.corner[1], f.corner[0]), sub(f.corner[2], f.corner[0]));
    f.lo = f.hi = f.corner[0];
    for (const V3 &p : f.corner) {
        f.lo = v3(std::min(f.lo.x, p.x), std::min(f.lo.y, p.y), std::min(f.lo.z, p.z));
        f.hi = v3(std::max(f.hi.x, p.x), std::max(f.hi.y, p.y), std::max(f.hi.z, p.z));
    }
    f.triangle = t;
    return f;
}

typedef std::vector<V3> Polygon;

// The part of `subject` on the inner side of the edge a->b of a face.
Polygon clipped(const Polygon &subject, const V3 &a, const V3 &b, const V3 &normal) {
    const V3 inward = cross(normal, sub(b, a));
    Polygon out;
    for (size_t i = 0; i < subject.size(); ++i) {
        const V3 &p = subject[i], &q = subject[(i + 1) % subject.size()];
        const double dp = dot(sub(p, a), inward), dq = dot(sub(q, a), inward);
        if (dp >= 0) out.push_back(p);
        if ((dp >= 0) != (dq >= 0)) out.push_back(lerp(p, q, dp / (dp - dq)));
    }
    return out;
}

bool overlap(const Face &a, const Face &b, Shared *out) {
    if (dot(a.normal, b.normal) < 0.999) return false;
    for (int k = 0; k < 3; ++k)
        if (std::fabs(dot(sub(a.corner[k], b.corner[0]), b.normal)) > SAME_PLANE) return false;
    Polygon common(a.corner, a.corner + 3);
    for (int k = 0; k < 3 && !common.empty(); ++k)
        common = clipped(common, b.corner[k], b.corner[(k + 1) % 3], b.normal);
    if (common.size() < 3) return false;
    V3 twice = v3(0, 0, 0), middle = v3(0, 0, 0);
    for (size_t i = 0; i < common.size(); ++i) {
        twice = add(twice, cross(common[i], common[(i + 1) % common.size()]));
        middle = add(middle, common[i]);
    }
    out->area = 0.5 * std::fabs(dot(twice, b.normal));
    out->at = mul(middle, 1.0 / common.size());
    out->normal = b.normal;
    return out->area >= LEAST_OVERLAP;
}

bool boxes_meet(const Face &a, const Face &b) {
    for (int k = 0; k < 3; ++k)
        if (along(a.lo, k) > along(b.hi, k) + SAME_PLANE || along(b.lo, k) > along(a.hi, k) + SAME_PLANE) return false;
    return true;
}

// Faces by the way they look, so only likely pairs are compared.
std::map<std::tuple<long, long, long>, std::vector<Face>> by_way(const std::vector<const TriMesh *> &meshes,
                                                                 const std::vector<size_t> &groups) {
    std::map<std::tuple<long, long, long>, std::vector<Face>> out;
    for (size_t m = 0; m < meshes.size(); ++m)
        for (size_t t = 0; t < meshes[m]->triangle_count(); ++t) {
            Face f = face_of(*meshes[m], t);
            if (length(f.normal) < 1e-9) continue;
            f.normal = normalise(f.normal);
            f.mesh = m;
            f.group = groups[m];
            out[{ std::lround(f.normal.x * 50), std::lround(f.normal.y * 50), std::lround(f.normal.z * 50) }]
                .push_back(f);
        }
    return out;
}

}  // namespace

std::vector<Shared> shared_faces(const std::vector<const TriMesh *> &meshes, const std::vector<size_t> &groups) {
    std::vector<Shared> out;
    for (auto &[way, faces] : by_way(meshes, groups)) {
        std::sort(faces.begin(), faces.end(), [](const Face &a, const Face &b) { return a.lo.x < b.lo.x; });
        for (size_t i = 0; i < faces.size(); ++i)
            for (size_t j = i + 1; j < faces.size() && faces[j].lo.x <= faces[i].hi.x + SAME_PLANE; ++j) {
                if (faces[i].group == faces[j].group || !boxes_meet(faces[i], faces[j])) continue;
                const bool ordered = faces[i].mesh < faces[j].mesh;
                const Face &a = faces[ordered ? i : j], &b = faces[ordered ? j : i];
                Shared s;
                if (!overlap(a, b, &s)) continue;
                s.a = a.mesh;
                s.b = b.mesh;
                s.triangle_a = a.triangle;
                s.triangle_b = b.triangle;
                out.push_back(s);
            }
    }
    return out;
}

int settle_shared_planes(const std::vector<TriMesh *> &meshes, const std::vector<size_t> &groups) {
    const std::vector<const TriMesh *> seen(meshes.begin(), meshes.end());
    std::set<std::pair<size_t, size_t>> solved;
    typedef std::tuple<long long, long long, long long> Place;
    const auto place = [](const V3 &p) {
        return Place(std::llround(p.x * 1e5), std::llround(p.y * 1e5), std::llround(p.z * 1e5));
    };
    // Every vertex at a moved place goes along, so the body stays closed.
    std::vector<std::map<Place, V3>> moves(meshes.size());
    for (const Shared &s : shared_faces(seen, groups)) {
        const bool a_loses = groups[s.a] < groups[s.b];
        const size_t loser = a_loses ? s.a : s.b, triangle = a_loses ? s.triangle_a : s.triangle_b;
        const TriMesh &m = *meshes[loser];
        for (int k = 0; k < 3; ++k) {
            const V3 &p = m.pos[m.idx[triangle * 3 + k]];
            // To SUNK below the winner's plane, which may itself be a hair off.
            const double depth = dot(sub(p, s.at), s.normal) + SUNK;
            if (depth > 0) moves[loser][place(p)] = mul(s.normal, -depth);
        }
        solved.insert({ s.a, s.b });
    }
    for (size_t i = 0; i < meshes.size(); ++i)
        for (V3 &p : meshes[i]->pos) {
            const auto found = moves[i].find(place(p));
            if (found != moves[i].end()) p = add(p, found->second);
        }
    return (int)solved.size();
}

}  // namespace daimodel
