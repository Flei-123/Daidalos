/* What the eye sees of water besides its surface from above (docs/DIVING.md): the
 * view under it, the line across the picture, and rooms that hold water or keep
 * it out. Needs dai_render_water() for the open water. */
#ifndef DAI_UNDERWATER_H
#define DAI_UNDERWATER_H

#include "dai_render.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DAI_WATER_ROOMS 16

typedef struct dai_water_look {
    dai_vec3 color, deep_color;     /* linear; what one sees into far water */
    float clarity;                  /* metres of sight                      */
    float motes;                    /* 0..1 specks drifting                 */
    float caustics;                 /* 0..1 dancing light                   */
} dai_water_look;

typedef struct dai_water_room {
    dai_vec3 lo, hi;                /* the box, axis aligned                */
    float level;                    /* of its water; <= lo.y = dry          */
    dai_water_look look;
} dai_water_room;

typedef struct dai_underwater_desc {
    const dai_water_room *rooms;    /* copied; the nearest DAI_WATER_ROOMS  */
    int room_count;
    dai_water_look open;            /* of the water of dai_render_water()   */
    float deep_at;                  /* metres down at which it is all deep colour */
    float time;                     /* seconds, moves motes and light        */
} dai_underwater_desc;

/* Every frame; NULL switches it off. */
DAI_API void dai_render_underwater(dai_renderer *r, const dai_underwater_desc *desc);

#ifdef __cplusplus
}
#endif

#endif
