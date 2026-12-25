/* Daidalos - what weather and plants make of a terrain's layers.
 *
 * The rock layer (layer 1 of dai_render_terrain) can be broken: walls of forty metres
 * down to what a pixel shows, computed in world space, so it has no tiles and no
 * seams near or far. What is level enough on it is a ledge. Layer 3 grows on ledges,
 * snow lies on them and on the other layers; the limits of both are frayed.
 *
 * Snow is drawn at every quality, broken rock at high and ultra. */
#ifndef DAI_GROUND_H
#define DAI_GROUND_H

#include "dai_render.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dai_ground_look {
    float    relief;        /* how rugged the rock is: 0 = smooth, 1 = limestone walls */
    float    stains;        /* 0..1, how dark its clefts and water streaks are    */
    float    ledge;         /* up part of the normal that makes a ledge, 0 -> 0.92 */
    float    growth;        /* 0..1, how much of the ledges layer 3 covers        */
    float    growth_to;     /* world Y above which nothing grows, 0 -> anywhere   */
    float    snow;          /* 0..1, 0 = none                                     */
    dai_vec3 snow_color;    /* linear albedo, all 0 -> white                      */
    float    snow_from;     /* world Y from which there is more than low_snow     */
    float    snow_full;     /* world Y above which every ledge is white;
                             * 0 for both -> 180 and 520                          */
    float    low_snow;      /* 0..1, how much lies below snow_from                */
} dai_ground_look;

/* Copied, stays until changed, costs nothing to change; NULL -> all 0. */
DAI_API void dai_render_ground_look(dai_renderer *r, const dai_ground_look *look);

#ifdef __cplusplus
}
#endif
#endif
