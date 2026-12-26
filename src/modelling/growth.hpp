// Branches that grow from given stems towards free places in a crown: trees,
// bushes, roots, dead wood. `branches` draws the wood, `scatter` sets its
// elements on the thin ends, so both stand on the same skeleton.
#ifndef DAI_MODELLING_GROWTH_HPP
#define DAI_MODELLING_GROWTH_HPP

#include "json_read.hpp"
#include "path.hpp"

#include <map>
#include <string>
#include <vector>

namespace daimodel {

/* From where it leaves another branch, inside that one, to its tip. */
struct Branch {
    std::vector<V3>     points;
    std::vector<double> radii;      /* one per point, never growing */
};

/* A round part of a crown. */
struct CrownBall { V3 at, radii; };

struct Growth {
    std::vector<CrownBall> crown;
    std::vector<Branch> branches;   /* the stems first */
};

using Growths = std::map<std::string, Growth>;

/* The "growths" table of a recipe: name -> grown branches. */
bool read_growths(const Json *table, Growths &out, std::string *err);

/* The growth a shape names, or null and an error. */
const Growth *growth_of(const Json &spec, const Growths *growths, std::string *err);

/* The stretches of all branches with a radius inside `lo`..`hi`. */
std::vector<Path> stretches(const Growth &growth, double lo, double hi);

} // namespace daimodel

#endif
