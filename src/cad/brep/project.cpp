#include "project.hpp"

#include <algorithm>

namespace daicad {
namespace {

/* Where surfaces only touch (a fillet on its wall) each step merely halves the way
 * to the line of contact, and a distance of 1e-14 is still 1e-7 off along it. */
const int ITERATIONS = 60;
const double ON = 1e-14;
const double STILL = 1e-12;
const double DEPENDENT = 1e-15;
const double FARTHEST = 2;      /* mm; a longer way means the surfaces do not meet here */

/* a y = b for the small system of up to a handful of surfaces. A normal that
 * repeats the ones before it (surfaces touching) adds no direction and is skipped. */
void solve_small(std::vector<std::vector<double>> a, std::vector<double> b, std::vector<double> &y) {
    const size_t n = b.size();
    for (size_t c = 0; c < n; ++c) {
        if (a[c][c] < DEPENDENT) continue;
        for (size_t r = c + 1; r < n; ++r) {
            const double k = a[r][c] / a[c][c];
            for (size_t i = c; i < n; ++i) a[r][i] -= k * a[c][i];
            b[r] -= k * b[c];
        }
    }
    y.assign(n, 0);
    for (size_t c = n; c-- > 0;) {
        if (a[c][c] < DEPENDENT) continue;
        double sum = b[c];
        for (size_t i = c + 1; i < n; ++i) sum -= a[c][i] * y[i];
        y[c] = sum / a[c][c];
    }
}

}  // namespace

V3 project(const std::vector<Surface> &surfaces, const std::vector<int> &ids, V3 from) {
    const size_t n = ids.size();
    V3 p = from;
    std::vector<V3> normals(n);
    std::vector<double> off(n), y;
    for (int round = 0; round < ITERATIONS; ++round) {
        double worst = 0;
        for (size_t i = 0; i < n; ++i) {
            const Surface &s = surfaces[(size_t)ids[i]];
            off[i] = -s.distance(p);
            normals[i] = s.gradient(p);
            worst = std::max(worst, std::fabs(off[i]));
        }
        if (worst < ON) break;
        std::vector<std::vector<double>> gram(n, std::vector<double>(n));
        for (size_t i = 0; i < n; ++i) {
            for (size_t j = 0; j < n; ++j) gram[i][j] = dot(normals[i], normals[j]);
        }
        solve_small(gram, off, y);
        const V3 before = p;
        for (size_t i = 0; i < n; ++i) p = add(p, mul(normals[i], y[i]));
        if (length(sub(p, before)) < STILL) break;
    }
    return length(sub(p, from)) < FARTHEST ? p : from;
}

}  // namespace daicad
