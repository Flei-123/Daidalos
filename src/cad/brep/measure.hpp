// Volume, area, centre of mass and box of a part.
#ifndef DAI_CAD_MEASURE_HPP
#define DAI_CAD_MEASURE_HPP

#include "brep.hpp"

namespace daicad {

struct Measures {
    double volume = 0, area = 0;            /* mm^3, mm^2 */
    V3     centroid = v3(0, 0, 0);          /* of the volume */
    V3     low = v3(0, 0, 0), high = v3(0, 0, 0);
};

/* Exact to far better than the facets: the mesh is refined onto the surfaces
 * and the results of two finenesses are extrapolated. */
Measures measure(const std::vector<Surface> &surfaces, const std::vector<Face> &faces, const FaceMesh &mesh);

}  // namespace daicad

#endif
