/* dai_air.h - air one can see far away, and mist that lies in banks.
 *
 * dai_render_fog() and dai_render_ground_fog() say how thick the air is and what
 * colour it has; both work without this. A dai_air adds what a landscape needs: a
 * haze that sets one mountain off from the next, and a ground fog that begins at the
 * level of a lake and lies in patches. Lamps light it where the effect
 * `light_shafts` is on (dai_effects.h).
 */
#ifndef DAI_AIR_H
#define DAI_AIR_H

#include "dai_render.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dai_air {
    float    haze;          /* per metre at height 0: a third of the light is left
                             * after 1 / haze metres. 0 = none                  */
    float    haze_height;   /* metres in which it falls to a third, 0 -> 1200   */
    dai_vec3 haze_color;    /* linear radiance of haze that fills the view.
                             * 0,0,0 -> the painted sky behind it (dai_sky.h)   */
    dai_vec3 sunward_color; /* the same towards `sunward`, where dawn is        */
    dai_vec3 sunward;       /* 0,0,0 -> the haze has one colour                 */

    float    fog_level;     /* height at which dai_render_ground_fog() begins   */
    float    banks;         /* 0 = that fog is even .. 1 = it lies in patches   */
    float    bank_size;     /* metres from one to the next, 0 -> 80             */
    dai_vec2 drift;         /* metres per second along x and z                  */
    float    time;          /* seconds, from the host: never the clock          */
} dai_air;

/* Copied, and in effect until changed. NULL removes it, the default. */
DAI_API void dai_render_air(dai_renderer *r, const dai_air *air);

#ifdef __cplusplus
}
#endif
#endif
