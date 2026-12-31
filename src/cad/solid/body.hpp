// A closed body as tagged polygons, and the booleans between bodies.
#ifndef DAI_CAD_BODY_HPP
#define DAI_CAD_BODY_HPP

#include "surface.hpp"

namespace daicad {

using Body = daiblock::Solid;

enum class Combine { ADD, CUT, INTERSECT };

void combine(Body &into, const Body &tool, Combine how);
/* Adds bodies into one: side by side where they cannot touch, united where they may. */
void gather(Body &into, const Body &more);
void move_body(Body &body, const Rigid &by, SurfaceTable &table);
bool bounds(const Body &body, V3 *low, V3 *high);
double signed_volume(const Body &body);
void turn_inside_out(Body &body);

}  // namespace daicad

#endif
