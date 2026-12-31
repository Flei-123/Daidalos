// The unknowns of a constrained sketch, shared between its reader and the
// constraint kinds.
#ifndef DAI_CAD_CONSTRAINED_HPP
#define DAI_CAD_CONSTRAINED_HPP

#include "profile.hpp"

#include <map>
#include <string>
#include <vector>

namespace daicad {

struct LineRef { std::string a, b; };
struct CircleRef {
    std::string centre, from, to;   /* from and to: arcs only */
    int    radius = -1;             /* index of the unknown, whole circles only */
    bool   ccw = true;
};

struct Constrained {
    std::vector<double> guess;                  /* x, y per point, then circle radii */
    std::map<std::string, int> points;          /* index of x */
    std::map<std::string, LineRef> lines;
    std::map<std::string, CircleRef> circles;   /* circles and arcs */

    P2 point(const std::vector<double> &x, const std::string &name) const {
        const int i = points.at(name);
        return { x[(size_t)i], x[(size_t)i + 1] };
    }
    double radius(const std::vector<double> &x, const CircleRef &c) const {
        return c.radius >= 0 ? x[(size_t)c.radius] : length2(point(x, c.from) - point(x, c.centre));
    }
};

}  // namespace daicad

#endif
