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
    bool             closed = false;   /* the last point is the first one again */

    double length() const;
    V3     position(double u) const;   /* u in 0..1 along the arc length */
    V3     tangent(double u) const;
    /* The bone under u: a segment belongs to the joint it starts at, with a
     * soft hand-over near each joint. */
    Weights weights(double u) const;

private:
    void locate(double u, size_t *segment, double *t) const;
};

/* [x,y,z], the name of a joint, or [joint, x,y,z] for a place that far from it.
 * `joint` becomes -1 for a plain coordinate. */
bool read_point(const Json *v, const Skeleton &skeleton, V3 *pos, int *joint, std::string *err);

/* A list of such points. */
bool read_path(const Json *list, const Skeleton &skeleton, Path &out, std::string *err);

/* Keeps the four strongest of `count` joint/weight pairs, normalised. */
Weights pick_weights(const int *joints, const double *weights, size_t count);

Weights blend_weights(const Weights &a, const Weights &b, double t);

} // namespace daimodel

#endif
