// Thick, sticky mass as triangles. No engine state and no memory: the same spec gives the
// same shape, so a replay and a jump in time show what playing showed.
#ifndef DAI_GAME_SLIME_SHAPE_HPP
#define DAI_GAME_SLIME_SHAPE_HPP

#include "../shapes/mesh_data.hpp"

namespace daigame {

struct SlimeSpec {
    float width = 1, height = 2;    // metres; a pipe is `width` wide inside
    float depth = 0.05f;            // of the runs on a wall
    float level = 1;                // 0..1 of the height that is reached
    float travel = 0;               // metres the mass has moved: up in a pipe, down a wall
    float seconds = 0;              // of the game: bubbles, drips
    float thickness = 0.6f;         // 0 = runs like oil .. 1 = like tar
    float bubbles = 0.4f, strands = 0.5f;               // 0..1
    float fall = 2;                 // metres drops fall below a wall before they are gone
    uint32_t seed = 1;
};

// Both stand on or hang from the origin: a pipe is filled from y = 0 upwards, a wall lies
// in the x-y plane, faces +Z and is wetted from y = height downwards.
MeshData slime_in_pipe(const SlimeSpec &spec);
MeshData slime_on_wall(const SlimeSpec &spec);

}  // namespace daigame

#endif
