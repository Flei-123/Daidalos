// Meshes of broken concrete without a world: slabs cracked into shards, and loose clods.
// Both fill the unit box of half extent 1, so a piece's own scale fits them to it.
#ifndef DAI_GAME_DESTRUCTION_RUBBLE_MESHES_HPP
#define DAI_GAME_DESTRUCTION_RUBBLE_MESHES_HPP

#include "../shapes/mesh_data.hpp"

#include <cstdint>

namespace daidestruct {

// A slab whose thin side is `thin` (0 x, 1 y, 2 z), split by dai_fracture into shards
// with ragged edges.
daigame::MeshData cracked_slab(int thin, uint32_t seed);
// An angular lump.
daigame::MeshData clod(uint32_t seed);
// The axis along which a box of these half extents is thinnest.
int thin_axis(dai_vec3 half);

}  // namespace daidestruct

#endif
