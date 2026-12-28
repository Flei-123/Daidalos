/* dai_storm.h - what a storm adds to the weather (docs/SEA.md): wind that slants the
 * rain, lightning behind the clouds, and places that waves have wetted.
 *
 * The light of a strike is dai_render_sun() for as long as it lasts; this is what is
 * seen of it in the sky. All of it is copied and stays until changed.
 */
#ifndef DAI_STORM_H
#define DAI_STORM_H

#include "dai_render.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The rain falls in a box that goes along with the camera, so the host says how far the
 * wind has carried it: a wind that changes must not move what has already drifted. */
DAI_API void dai_render_rain_wind(dai_renderer *r, dai_vec2 speed, dai_vec2 moved);

typedef struct dai_lightning {
    dai_vec3 toward;        /* from the camera to where it is, any length        */
    float    glow;          /* light it throws on the clouds, 0 = none now       */
    float    bolt;          /* brightness of the bolt itself, 0 = hidden by them */
    float    shape;         /* 0..1, another number, another bolt                */
} dai_lightning;

/* Clouds light up only in a painted sky (dai_sky.h). NULL = no lightning. */
DAI_API void dai_render_lightning(dai_renderer *r, const dai_lightning *lightning);

#define DAI_WET_SPOTS 16

/* Surfaces around it are wet, whatever the weather. */
typedef struct dai_wet_spot {
    dai_vec3 at;
    float    radius;
    float    wetness;       /* 0..1 */
} dai_wet_spot;

/* At most DAI_WET_SPOTS, the rest is ignored. */
DAI_API void dai_render_wet_spots(dai_renderer *r, const dai_wet_spot *spots, uint32_t count);

#ifdef __cplusplus
}
#endif
#endif
