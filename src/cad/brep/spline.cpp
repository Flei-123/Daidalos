#include "spline.hpp"

namespace daicad {
namespace {

/* The four cubic basis functions that are not zero on knots[span] .. knots[span+1],
 * evaluated at `u` (Cox - de Boor). */
void basis(const std::vector<double> &knots, size_t span, double u, double out[4]) {
    double left[4], right[4];
    out[0] = 1;
    for (int degree = 1; degree <= 3; ++degree) {
        left[degree] = u - knots[span + 1 - (size_t)degree];
        right[degree] = knots[span + (size_t)degree] - u;
        double carried = 0;
        for (int r = 0; r < degree; ++r) {
            const double part = out[r] / (right[r + 1] + left[degree - r]);
            out[r] = carried + right[r + 1] * part;
            carried = left[degree - r] * part;
        }
        out[degree] = carried;
    }
}

}  // namespace

void spline_through(const std::vector<V3> &p, V3 first, V3 last, Curve &out) {
    const size_t n = p.size();
    std::vector<double> at{ 0 };
    for (size_t i = 1; i < n; ++i) at.push_back(at.back() + length(sub(p[i], p[i - 1])));
    out.knots.assign(4, 0);
    out.knots.insert(out.knots.end(), at.begin() + 1, at.end() - 1);
    out.knots.insert(out.knots.end(), 4, at.back());
    std::vector<V3> &d = out.control;
    d.assign(n + 2, v3(0, 0, 0));
    d[0] = p[0];
    d[1] = add(p[0], mul(first, at[1] / 3));
    d[n + 1] = p[n - 1];
    d[n] = sub(p[n - 1], mul(last, (at[n - 1] - at[n - 2]) / 3));
    /* At inner point i three controls meet: d[i], d[i+1], d[i+2]. With d[1] and d[n]
     * fixed by the end directions that is a tridiagonal system for d[2..n-1]. */
    std::vector<double> upper(n, 0);
    std::vector<V3> right(n, v3(0, 0, 0));
    for (size_t i = 1; i + 1 < n; ++i) {
        double w[4];
        basis(out.knots, i + 3, at[i], w);
        V3 rhs = p[i];
        double low = w[0], diagonal = w[1], high = w[2];
        if (i == 1) { rhs = sub(rhs, mul(d[1], low)); low = 0; }
        if (i == n - 2) { rhs = sub(rhs, mul(d[n], high)); high = 0; }
        const double pivot = diagonal - low * upper[i - 1];
        upper[i] = high / pivot;
        right[i] = mul(sub(rhs, mul(right[i - 1], low)), 1 / pivot);
    }
    for (size_t i = n - 2; i >= 1; --i) d[i + 1] = sub(right[i], i == n - 2 ? v3(0, 0, 0) : mul(d[i + 2], upper[i]));
}

}  // namespace daicad
