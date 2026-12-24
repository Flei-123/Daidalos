// Straightens a bent body, so that a pattern can run along it: scales follow a
// neck, grain follows a branch.
#ifndef DAI_MODELLING_FLOW_HPP
#define DAI_MODELLING_FLOW_HPP

#include "path.hpp"

namespace daimodel {

class Flow {
public:
    /* A list of paths. One through "*_l" joints brings its twin along. */
    static bool read(const Json &paths, const Skeleton &skeleton, Flow &out, std::string *err);

    bool empty() const { return chains_.empty(); }

    /* The point as if its chain were a straight line along z. */
    struct Straight { V3 p, normal; double weight = 0; };
    static const int kMost = 2;                      /* chains that may share a point */
    /* Fills `out` with the nearest chains, weights summing to 1; returns how many. */
    int straighten(V3 p, V3 normal, Straight out[kMost]) const;

private:
    struct Knot { V3 pos, side, lift, forward; double at = 0, radius = 0.1; };
    using Chain = std::vector<Knot>;
    struct Place { size_t knot = 0; double t = 0, distance = 1e30; };

    static Chain chain_of(const Path &path, const Skeleton &skeleton);
    static Place nearest(const Chain &chain, V3 p);
    static Straight straight(const Chain &chain, const Place &place, V3 p, V3 normal);

    std::vector<Chain> chains_;
};

} // namespace daimodel

#endif
