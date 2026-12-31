// Levenberg-Marquardt for the few hundred unknowns of a sketch.
#ifndef DAI_CAD_SOLVER_HPP
#define DAI_CAD_SOLVER_HPP

#include <functional>
#include <vector>

namespace daicad {

using Residuals = std::function<void(const std::vector<double> &x, std::vector<double> &r)>;

struct Solution {
    bool   met = false;
    double worst = 0;           /* largest residual left */
    size_t worst_equation = 0;
    int    freedom = 0;         /* unknowns no equation holds */
};

/* Moves `x` from its guess to the nearest point where every residual is zero. */
Solution solve(const Residuals &residuals, std::vector<double> &x);

}  // namespace daicad

#endif
