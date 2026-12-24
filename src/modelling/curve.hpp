// Interpolation through given values: cross sections of a hull, poses of a clip.
#ifndef DAI_MODELLING_CURVE_HPP
#define DAI_MODELLING_CURVE_HPP

namespace daimodel {

/* A smooth curve through b and c with its neighbours a and d; the spacing of
 * the four counts, so a short gap next to a long one does not overshoot. */
inline double curve(double a, double b, double c, double d, double ta, double tb, double tc, double td, double t) {
    const double w = tc - tb;
    if (w <= 0) return b;
    const double left = tc > ta ? (c - a) / (tc - ta) : 0, right = td > tb ? (d - b) / (td - tb) : 0;
    const double u = (t - tb) / w, u2 = u * u, u3 = u2 * u;
    return (2 * u3 - 3 * u2 + 1) * b + (u3 - 2 * u2 + u) * w * left + (3 * u2 - 2 * u3) * c + (u3 - u2) * w * right;
}

} // namespace daimodel

#endif
