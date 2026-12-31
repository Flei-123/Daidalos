// The triangles that show a recovered solid.
#ifndef DAI_CAD_TRIANGULATE_HPP
#define DAI_CAD_TRIANGULATE_HPP

#include "brep.hpp"
#include "soup.hpp"

namespace daicad {

/* Flat faces are cut anew from their rim, which drops the slivers the booleans left
 * inside them; round faces keep their polygons, whose corners carry the curvature.
 * `face_of` says which face each polygon of `soup` belongs to. */
void triangulate(Soup &soup, const std::vector<int> &face_of, const Brep &brep, FaceMesh &out);

}  // namespace daicad

#endif
