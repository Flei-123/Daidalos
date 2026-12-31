#include "measure.hpp"

#include "project.hpp"

#include <algorithm>
#include <unordered_map>

namespace daicad {
namespace {

const int FINEST = 2;       /* times every triangle is split for the finer of the two sums */

uint64_t side_key(int a, int b) {
    return ((uint64_t)(uint32_t)std::min(a, b) << 32) | (uint32_t)std::max(a, b);
}

/* A side of a triangle and the surfaces it runs on. */
using Side = const std::vector<int> *;

struct Sums {
    double volume = 0, area = 0;
    V3 moment = v3(0, 0, 0);
};

struct Integrator {
    const std::vector<Surface> &surfaces;
    V3   origin;                /* sums are taken around it, so far off parts keep their digits */
    V3   low, high;
    Sums at[FINEST + 1];        /* per number of splits */

    void add_triangle(const V3 p[3], const Face &face, Sums &sums) const {
        const V3 a = sub(p[0], origin), b = sub(p[1], origin), c = sub(p[2], origin);
        const double v = dot(a, cross(b, c)) / 6;
        const Surface &s = surfaces[(size_t)face.surface];
        const V3 n = cross(sub(b, a), sub(c, a));
        sums.volume += v;
        /* Signed by the face's own direction: a sliver folded over by refining must
         * take away, not add. */
        const V3 facing = s.gradient(mul(add(p[0], add(p[1], p[2])), 1.0 / 3));
        sums.area += dot(n, facing) * (face.outward ? 1 : -1) / 2;
        sums.moment = add(sums.moment, mul(add(a, add(b, c)), v / 4));
    }

    /* side[k] runs from corner k to corner k + 1; new sides inside stay on the face. */
    void split(const V3 p[3], const Side side[3], const Face &face, const std::vector<int> &inside, int depth) {
        add_triangle(p, face, at[depth]);
        if (depth == FINEST) {
            for (int k = 0; k < 3; ++k) {
                low = v3(std::min(low.x, p[k].x), std::min(low.y, p[k].y), std::min(low.z, p[k].z));
                high = v3(std::max(high.x, p[k].x), std::max(high.y, p[k].y), std::max(high.z, p[k].z));
            }
            return;
        }
        V3 m[3];
        for (int k = 0; k < 3; ++k) m[k] = project(surfaces, *side[k], mul(add(p[k], p[(k + 1) % 3]), 0.5));
        for (int k = 0; k < 3; ++k) {
            const int before = (k + 2) % 3;
            const V3 corner[3] = { p[k], m[k], m[before] };
            const Side sides[3] = { side[k], &inside, side[before] };
            split(corner, sides, face, inside, depth + 1);
        }
        const Side sides[3] = { &inside, &inside, &inside };
        split(m, sides, face, inside, depth + 1);
    }
};

double extrapolate(double coarse, double fine) { return fine + (fine - coarse) / 3; }

}  // namespace

Measures measure(const std::vector<Surface> &surfaces, const std::vector<Face> &faces, const FaceMesh &mesh) {
    Measures out;
    if (mesh.triangles.empty()) return out;
    std::unordered_map<uint64_t, std::vector<int>> on;
    for (const Triangle &t : mesh.triangles)
        for (int k = 0; k < 3; ++k) {
            std::vector<int> &ids = on[side_key(t.v[k], t.v[(k + 1) % 3])];
            const int s = faces[(size_t)t.face].surface;
            if (std::find(ids.begin(), ids.end(), s) == ids.end()) ids.push_back(s);
        }
    const V3 first = mesh.points[(size_t)mesh.triangles[0].v[0]];
    Integrator sums{ surfaces, first, first, first, {} };
    for (const Triangle &t : mesh.triangles) {
        V3 p[3];
        Side side[3];
        for (int k = 0; k < 3; ++k) {
            p[k] = mesh.points[(size_t)t.v[k]];
            side[k] = &on.at(side_key(t.v[k], t.v[(k + 1) % 3]));
        }
        const Face &face = faces[(size_t)t.face];
        const std::vector<int> inside{ face.surface };
        sums.split(p, side, face, inside, 0);
    }
    const Sums &coarse = sums.at[FINEST - 1], &fine = sums.at[FINEST];
    out.low = sums.low;
    out.high = sums.high;
    out.volume = extrapolate(coarse.volume, fine.volume);
    out.area = extrapolate(coarse.area, fine.area);
    out.centroid = add(first, mul(fine.moment, 1 / fine.volume));
    return out;
}

}  // namespace daicad
