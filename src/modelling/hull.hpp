// A body given by its cross sections: a car, a boat, a bottle, a shoe. Between
// two sections the outline changes smoothly, so few of them make a clean form.
#ifndef DAI_MODELLING_HULL_HPP
#define DAI_MODELLING_HULL_HPP

#include "json_read.hpp"

#include <vector>

namespace daimodel {

struct OutlinePoint { double a = 0, b = 0; };
using Outline = std::vector<OutlinePoint>;

class Hull {
public:
    /* { "axis": "z", "half": true, "inflate": 0,
     *   "stations": [{ "at": 1.2, "outline": [[a, b], [a, b, 1], ...] }, ...] }
     * a and b are the two other axes: x,y along z; z,y along x; x,z along y. A
     * third number 1 makes a point a corner. "half" outlines run from the lower
     * middle to the upper middle and are mirrored in a = 0. */
    static bool read(const Json &spec, Hull &out, std::string *err);

    double distance(V3 p) const;          /* negative inside */
    void   bounds(V3 *lo, V3 *hi) const;
    double box_distance(V3 p) const;      /* cheap: the hull is at least this far away */

private:
    void   split(V3 p, OutlinePoint *flat, double *along) const;
    double outline_distance(OutlinePoint p, double along) const;

    int    axis_ = 2;
    bool   half_ = false;
    double inflate_ = 0, from_ = 0, to_ = 1;
    V3     lo_, hi_;
    std::vector<Outline> slices_;         /* evenly spaced from from_ to to_ */
};

} // namespace daimodel

#endif
