// What lies on a dirty way or square, as triangles laid on the ground the caller
// describes. No engine state: the same spec and ground give the same dirt.
#ifndef DAI_GAME_DIRT_LAYOUT_HPP
#define DAI_GAME_DIRT_LAYOUT_HPP

#include "../shapes/mesh_data.hpp"

#include <functional>

namespace daigame {

enum DirtLayer { DIRT_MUD, DIRT_PUDDLE, DIRT_TRACK, DIRT_PAPER, DIRT_DEBRIS, DIRT_SNOW, DIRT_LAYERS };

struct DirtSpec {
    const char *points = "";        // "x,z x,z ...": a way; "" = the area
    float area_x = 8, area_z = 8;   // metres, around the origin
    float width = 4;                // of the way
    float mud = 0, puddles = 0, ruts = 0, snow = 0;     // 0..1
    float litter = 0;               // pieces per square metre
    uint32_t seed = 1;
};

// Height of the ground below (x, z), in the same space as the points.
typedef std::function<float(float x, float z)> GroundHeight;

struct DirtMeshes {
    MeshData layers[DIRT_LAYERS];
};

DirtMeshes lay_dirt(const DirtSpec &spec, const GroundHeight &ground);

}  // namespace daigame

#endif
