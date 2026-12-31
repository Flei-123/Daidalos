// The boolean's polygons as one closed mesh with shared points, so every polygon
// edge knows its neighbour.
#ifndef DAI_CAD_SOUP_HPP
#define DAI_CAD_SOUP_HPP

#include "../solid/body.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace daicad {

struct Soup {
    struct Polygon {
        std::vector<int> v;
        int tag;
        V3  normal;
    };
    std::vector<V3>      points;
    std::vector<Polygon> polygons;
    std::unordered_map<uint64_t, int> owner;    /* directed edge -> polygon */

    static uint64_t key(int a, int b) { return ((uint64_t)(uint32_t)a << 32) | (uint32_t)b; }
    int across(int a, int b) const { return owner.at(key(b, a)); }
    /* False unless the body is closed: every edge once in each direction. */
    bool build(const Body &body, std::string *error);
};

}  // namespace daicad

#endif
