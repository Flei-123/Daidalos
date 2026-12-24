/* dai_weather.h - rain, and what it leaves on the ground (docs/LIGHTING.md).
 *
 * Wet surfaces turn darker and smooth, level ones gather puddles. Only what
 * lies under open sky gets wet: the renderer looks down on the scene once and
 * keeps that picture until something in it moves. The fog is dai_render_fog().
 */
#ifndef DAI_WEATHER_H
#define DAI_WEATHER_H

#include "dai_render.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dai_weather {
    float wetness;      /* 0 dry .. 1 soaked, with puddles                     */
    float rain;         /* 0 none .. 1 downpour: falling streaks, rings in
                         * puddles. It does not wet the ground by itself       */
    float seconds;      /* the host's clock; the same value draws the same rain */
} dai_weather;

/* Copied, and in effect until changed. NULL is dry weather, the default. */
DAI_API void dai_render_weather(dai_renderer *r, const dai_weather *weather);

#ifdef __cplusplus
}
#endif
#endif
