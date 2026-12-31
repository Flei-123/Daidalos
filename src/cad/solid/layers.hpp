// The one mesher of the kernel: rings of points, layer after layer, stitched into
// side faces and closed by two caps. Extrusions, revolutions and sweeps differ
// only in where their rings are.
#ifndef DAI_CAD_LAYERS_HPP
#define DAI_CAD_LAYERS_HPP

#include "../sketch/profile.hpp"
#include "body.hpp"

#include <string>

namespace daicad {

/* One ring per loop of the region; rings of all layers have matching points. */
using Rings = std::vector<std::vector<V3>>;

struct Layers {
    std::vector<Rings> rings;                               /* [layer][loop][point] */
    std::vector<std::vector<std::vector<int>>> tags;        /* [band][loop][edge] */
    bool closed = false;                                    /* the last layer meets the first: no caps */
    /* The two ends flattened into their own planes, for triangulating. */
    std::vector<std::vector<P2>> first_flat, last_flat;
    int first_tag = -1, last_tag = -1;
};

bool mesh_layers(const Layers &layers, Body &out, std::string *error);

}  // namespace daicad

#endif
