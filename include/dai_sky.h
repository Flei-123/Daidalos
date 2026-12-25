/* dai_sky.h - the sky behind the scene: photographed, or painted with clouds
 * (docs/LIGHTING.md).
 *
 * Either is only what is seen, in the background and in reflections; sun and
 * ambient light are set as usual. A photograph is longitude/latitude: its middle
 * faces -Z, its right half +X.
 */
#ifndef DAI_SKY_H
#define DAI_SKY_H

#include "dai_render.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Radiance as RGB9E5, row 0 on top; copied. NULL goes back to the painted sky
 * of dai_render_ambient() and dai_render_fog(). */
DAI_API dai_result dai_render_sky_picture(dai_renderer *r, const uint32_t *rgb9e5, uint32_t width, uint32_t height);
/* `turn` in degrees around +Y, against the clock seen from above. What is
 * brighter than `brightest` is the sun: reflections leave it to the sun light.
 * 0 = the picture has none. */
DAI_API void dai_render_sky_look(dai_renderer *r, float brightness, float turn, float brightest);

#define DAI_SKY_STOPS 10

typedef struct dai_sky_stop {
    float    up;            /* sine of the height above the horizon, rising     */
    dai_vec3 color;         /* linear radiance there                            */
} dai_sky_stop;

/* A sky of any hour that moves with `time`: the same time gives the same sky.
 * Lists shorter than DAI_SKY_STOPS end with a count. */
typedef struct dai_painted_sky {
    dai_sky_stop sunward_stops[DAI_SKY_STOPS];  /* above the brightest part of the horizon */
    uint32_t     sunward_count;
    dai_sky_stop away_stops[DAI_SKY_STOPS];     /* everywhere else; count 0 -> the same */
    uint32_t     away_count;
    dai_vec3     sunward;       /* where that part is, height does not matter   */
    float        glow_begins;   /* degrees beside it, 0 -> 37                   */
    float        glow_full;     /* 0 -> 4                                       */

    float        clouds;        /* 0..1, how much of the sky streaks can cover  */
    float        heaps;         /* 0..1, the same for heaped clouds             */
    dai_vec3     cloud_low;     /* radiance of streaks near the horizon and of
                                 * the shaded side of heaps ...                 */
    float        cloud_low_up;  /* ... below this sine of the height            */
    dai_vec3     cloud_high;    /* high streaks, heaps in the sun               */
    float        cloud_high_up; /* 0 -> 0.31                                    */
    dai_vec2     cloud_drift;   /* along x and z per second, 1 = the height of the
                                 * clouds; 0.004 is a calm morning              */
    float        cloud_change;  /* per second, how fast they change shape       */

    float        stars;         /* brightness, 0 = none                         */
    float        stars_up;      /* they begin at this sine of the height        */
    float        time;          /* seconds, from the host: never the clock      */
} dai_painted_sky;

/* Copied, stays until changed. NULL goes back to the plain gradient. A photographed
 * sky wins over it. */
DAI_API void dai_render_painted_sky(dai_renderer *r, const dai_painted_sky *sky);

#ifdef __cplusplus
}
#endif
#endif
