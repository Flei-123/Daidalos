// From the faceted result of the booleans back to exact faces, edges and vertices.
#ifndef DAI_CAD_RECOVER_HPP
#define DAI_CAD_RECOVER_HPP

#include "../solid/body.hpp"
#include "brep.hpp"

#include <string>

namespace daicad {

bool recover(const Body &body, const SurfaceTable &table, Brep &out, FaceMesh &mesh, std::string *error);

}  // namespace daicad

#endif
