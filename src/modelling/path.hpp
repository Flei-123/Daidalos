// A polyline through points or joints, optionally smoothed. Lofts, membranes
// and scattered elements all travel along one of these.
#ifndef DAI_MODELLING_PATH_HPP
#define DAI_MODELLING_PATH_HPP

#include "skeleton.hpp"

namespace daimodel {

struct Path {
    std::vector<V3>  points;
    std::vector<int> joints;    /* per point, -1 where it is a plain coordinate */
    bool             smooth = false;

    double length() const;
    V3     position(double u) const;   /* u in 0..1 along the arc length */
    V3     tangent(double u) const;
    /* The bone under u: a segment belongs to the joint it starts at, with a
     * soft hand-over near each joint. */
    Weights weights(double u) const;

private:
    void locate(double u, size_t *segment, double *t) const;
};

/* A list of [x,y,z] and joint names. */
bool read_path(const Json *list, const Skeleton &skeleton, Path &out, std::string *err);

/* Keeps the four strongest of `count` joint/weight pairs, normalised. */
Weights pick_weights(const int *joints, const double *weights, size_t count);

Weights blend_weights(const Weights &a, const Weights &b, double t);

} // namespace daimodel

#endif
