// Flat outlines with a depth: what `plate` and `text` have in common.
#ifndef DAI_MODELLING_FLAT_HPP
#define DAI_MODELLING_FLAT_HPP

#include "json_read.hpp"
#include "mesh.hpp"

#include <string>
#include <vector>

namespace daimodel {

struct Point { double x, y; };

Point operator-(Point a, Point b);
double turn(Point a, Point b);
Point unit(Point a);
double area(const std::vector<Point> &loop);      /* above 0 = counter clockwise */

/* The outline first, counter clockwise, then its holes, clockwise. Reads
 * "depth", "rim", "rim_steps" and "inset" of the shape; front to +z. */
bool extrude(const std::vector<std::vector<Point>> &rings, const Json &spec, TriMesh &out, std::string *err);

} // namespace daimodel

#endif
