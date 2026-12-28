// One baked light out of several: a scene and the parts attached to it
// (docs/STREAMING.md). The renderer takes one light map and one probe grid.
#ifndef DAI_LIGHT_MERGE_HPP
#define DAI_LIGHT_MERGE_HPP

#include "baked_light.hpp"

#include <vector>

namespace dailight {

struct PlacedLight {
    const BakedLight *light = nullptr;
    dai_vec3 offset{};              // where its scene sits; it may not be turned
    uint32_t first_node = 0;        // added to the node ids it was baked with
};

// Pages, pieces and groups are appended; the probe grids are sampled into one
// grid around all of them, where a later light wins. A light whose pages have
// another size than the first one's keeps its probes and loses its light map.
BakedLight merge_lights(const std::vector<PlacedLight> &lights);

}  // namespace dailight
#endif
