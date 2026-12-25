/* Daidalos - snowy rock for mountains.
 *
 * Replaces the look of the terrain's layers by broken limestone with snow on its
 * ledges: relief from walls of forty metres down to what a pixel shows, computed in
 * world space, so it has no tiles and no seams near or far. Snow lies where the rock
 * is flat enough and the land high enough; both limits are frayed, which leaves
 * patches on wooded slopes.
 *
 * Drawn at high and ultra quality; low and medium keep the layers of
 * dai_render_terrain, so give those colours that fit. */
#ifndef DAI_ALPINE_H
#define DAI_ALPINE_H

#include "dai_render.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dai_alpine_ground {
    dai_vec3 rock_light;    /* linear albedo, all 0 -> grey limestone          */
    dai_vec3 rock_dark;     /* all 0 -> slate                                  */
    dai_vec3 snow;          /* all 0 -> white                                  */
    float    relief;        /* how rugged, 0 -> 1                              */
    float    snow_from;     /* world Y from which there is more than low_snow  */
    float    snow_full;     /* world Y above which every ledge is white;
                             * 0 for both -> 180 and 520                       */
    float    low_snow;      /* 0..1, how much lies below snow_from             */
    float    ledge;         /* up part of the normal that holds snow, 0 -> 0.92 */
} dai_alpine_ground;

/* Copied, stays until changed; NULL goes back to the terrain's layers. */
DAI_API void dai_render_alpine_ground(dai_renderer *r, const dai_alpine_ground *ground);

#ifdef __cplusplus
}
#endif
#endif
