/* Daidalos - glass that glows from within.
 *
 * A plate of edge-lit glass is a dim body whose light gathers along its outline.
 * dai_glow_map() paints that as an emissive map for a flat mesh; the material's
 * emissive_rim (dai_render.h) lets a clear shell around it carry light at its bevels.
 * What glows has to light its surroundings, too: dai_glow_lamps() makes the two area
 * lamps in front of and behind the plate from the same glow, so the light on water,
 * mist and snow always matches what is seen. No Vulkan in here. */
#ifndef DAI_GLOW_H
#define DAI_GLOW_H

#include "dai_render.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dai_glow_look {
    dai_vec3 body;          /* linear colour far from any edge                 */
    dai_vec3 edge;          /* colour the light turns to along the outline     */
    float    reach;         /* how far in the edge shines, in units of the
                             * outline, 0 -> 3 % of `extent`                   */
    float    sheet;         /* height of the sheets the plate is stacked of,
                             * faintly unlike each other; 0 = one piece        */
} dai_glow_look;

/* Paints the emissive map (use DAI_TEXTURE_COLOR_MAP) of the plate inside `outline`
 * into `rgba`, size * size * 4 bytes. The map covers a square of side `extent`
 * around the origin; u and v grow with x and y. Returns what to give the material as
 * `emissive` in all three channels to see the look at brightness 1: scale that to
 * animate the glow. 0 when an argument makes no sense. */
DAI_API float dai_glow_map(const dai_vec2 *outline, uint32_t points, float extent, const dai_glow_look *look,
                           uint32_t size, uint8_t *rgba);

typedef struct dai_glow_plate {
    dai_vec3 center;
    dai_vec3 front;         /* unit, out of the plate's face                   */
    dai_vec3 right;         /* unit, along its face                            */
    float    depth;         /* metres between front and back                   */
    float    size;          /* metres, side of the square that lights          */
    dai_vec3 color;         /* linear                                          */
    float    glow;          /* the brightness the material shows               */
    float    front_boost;   /* times brighter than the glass looks, 0 -> 1.    */
    float    back_boost;    /* A picture exposed for the glass needs more, or
                             * the valley around it stays dark                 */
    float    range;         /* metres the light carries                        */
} dai_glow_plate;

/* out[0] shines from the front, out[1] from the back. Surfaces do not mirror them:
 * what they show is the plate itself. */
DAI_API void dai_glow_lamps(const dai_glow_plate *plate, dai_light out[2]);

#ifdef __cplusplus
}
#endif
#endif
