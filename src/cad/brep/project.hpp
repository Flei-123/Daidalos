// Moving a point of the faceted working mesh onto the exact surfaces it belongs to.
#ifndef DAI_CAD_PROJECT_HPP
#define DAI_CAD_PROJECT_HPP

#include "../solid/surface.hpp"

#include <vector>

namespace daicad {

/* The nearest point of the intersection of `ids`; `from` itself if there is none
 * close by. */
V3 project(const std::vector<Surface> &surfaces, const std::vector<int> &ids, V3 from);

}  // namespace daicad

#endif
