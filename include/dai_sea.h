/* dai_sea.h - waves that move the water of dai_render_water() up and down
 * (docs/SEA.md).
 *
 * The renderer does not make them: it is given the surface as the simulation has it,
 * so a boat lies in the picture where it lies in the physics. src/sea/ calculates it.
 * The surface is the sum of a few squares that repeat, each turned its own way.
 */
#ifndef DAI_SEA_H
#define DAI_SEA_H

#include "dai_render.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DAI_SEA_TILES 3

typedef struct dai_sea_desc {
    uint32_t side;              /* points per side of a tile, a power of two, up to 256 */
    float    metres[DAI_SEA_TILES];     /* side of each tile in the world */
    float    turn[DAI_SEA_TILES];       /* radians around y               */
    /* DAI_SEA_TILES * side * side times four numbers, tile after tile, z after x: */
    const float *moved;         /* metres along x, y and z from the place at rest, the last unused */
    const float *slopes;        /* climb per metre along x and z, the sum of their squares, and how much
                                 * the water there is or was squeezed together, 1 = it folds */
    float    height;            /* metres, trough to crest of the higher waves  */
    float    foam;              /* 0..1: how little squeezing makes foam        */
    float    calm_depth;        /* metres of water below which waves get lower  */
} dai_sea_desc;

/* Copied, stays until changed; NULL is a level surface again, the default. */
DAI_API void dai_render_sea(dai_renderer *r, const dai_sea_desc *desc);

#ifdef __cplusplus
}
#endif
#endif
