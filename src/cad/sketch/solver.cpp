#include "solver.hpp"

#include <algorithm>
#include <cmath>

namespace daicad {
namespace {

const int MAX_ITERATIONS = 200;
const double MET = 1e-9;                /* millimetres */
const double STEP = 1e-7;               /* of the numeric derivative */
const double RANK_TOL = 1e-5;

using Matrix = std::vector<std::vector<double>>;

double squared(const std::vector<double> &r) {
    double sum = 0;
    for (double v : r) sum += v * v;
    return sum;
}

/* jacobian[equation][unknown], central differences */
Matrix jacobian(const Residuals &residuals, std::vector<double> x, size_t equations) {
    Matrix j(equations, std::vector<double>(x.size(), 0));
    std::vector<double> ahead, behind;
    for (size_t u = 0; u < x.size(); ++u) {
        const double keep = x[u];
        x[u] = keep + STEP;
        residuals(x, ahead);
        x[u] = keep - STEP;
        residuals(x, behind);
        x[u] = keep;
        for (size_t e = 0; e < equations; ++e) j[e][u] = (ahead[e] - behind[e]) / (2 * STEP);
    }
    return j;
}

/* Gaussian elimination with column pivoting; returns the rank of `a`. */
int rank_of(Matrix a) {
    const size_t rows = a.size(), columns = rows ? a[0].size() : 0;
    size_t rank = 0;
    for (size_t c = 0; c < columns && rank < rows; ++c) {
        size_t best = rank;
        for (size_t r = rank + 1; r < rows; ++r)
            if (std::fabs(a[r][c]) > std::fabs(a[best][c])) best = r;
        if (std::fabs(a[best][c]) < RANK_TOL) continue;
        std::swap(a[best], a[rank]);
        for (size_t r = rank + 1; r < rows; ++r) {
            const double k = a[r][c] / a[rank][c];
            for (size_t i = c; i < columns; ++i) a[r][i] -= k * a[rank][i];
        }
        ++rank;
    }
    return (int)rank;
}

bool linear_solve(Matrix a, std::vector<double> b, std::vector<double> &x) {
    const size_t n = b.size();
    for (size_t c = 0; c < n; ++c) {
        size_t best = c;
        for (size_t r = c + 1; r < n; ++r)
            if (std::fabs(a[r][c]) > std::fabs(a[best][c])) best = r;
        if (std::fabs(a[best][c]) < 1e-30) return false;
        std::swap(a[best], a[c]);
        std::swap(b[best], b[c]);
        for (size_t r = c + 1; r < n; ++r) {
            const double k = a[r][c] / a[c][c];
            for (size_t i = c; i < n; ++i) a[r][i] -= k * a[c][i];
            b[r] -= k * b[c];
        }
    }
    x.assign(n, 0);
    for (size_t c = n; c-- > 0;) {
        double sum = b[c];
        for (size_t i = c + 1; i < n; ++i) sum -= a[c][i] * x[i];
        x[c] = sum / a[c][c];
    }
    return true;
}

/* One damped step: (J'J + damping) d = -J'r */
bool step(const Matrix &j, const std::vector<double> &r, double damping, std::vector<double> &d) {
    const size_t n = j.empty() ? 0 : j[0].size();
    Matrix normal(n, std::vector<double>(n, 0));
    std::vector<double> rhs(n, 0);
    for (size_t e = 0; e < j.size(); ++e)
        for (size_t a = 0; a < n; ++a) {
            if (j[e][a] == 0) continue;
            rhs[a] -= j[e][a] * r[e];
            for (size_t b = 0; b < n; ++b) normal[a][b] += j[e][a] * j[e][b];
        }
    for (size_t a = 0; a < n; ++a) normal[a][a] += damping * (1 + normal[a][a]);
    return linear_solve(normal, rhs, d);
}

}  // namespace

Solution solve(const Residuals &residuals, std::vector<double> &x) {
    std::vector<double> r, trial_r, d;
    residuals(x, r);
    double damping = 1e-3;
    for (int i = 0; i < MAX_ITERATIONS && squared(r) > MET * MET * 0.01; ++i) {
        const Matrix j = jacobian(residuals, x, r.size());
        if (!step(j, r, damping, d)) { damping *= 10; continue; }
        std::vector<double> trial = x;
        for (size_t u = 0; u < x.size(); ++u) trial[u] += d[u];
        residuals(trial, trial_r);
        if (squared(trial_r) < squared(r)) {
            x = trial;
            r = trial_r;
            damping = std::max(damping * 0.3, 1e-10);
        } else if ((damping *= 8) > 1e12) {
            break;
        }
    }
    Solution out;
    for (size_t e = 0; e < r.size(); ++e)
        if (std::fabs(r[e]) > out.worst) { out.worst = std::fabs(r[e]); out.worst_equation = e; }
    out.met = out.worst < MET * 100;
    out.freedom = (int)x.size() - rank_of(jacobian(residuals, x, r.size()));
    return out;
}

}  // namespace daicad
