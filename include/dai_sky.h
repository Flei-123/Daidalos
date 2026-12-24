/* dai_sky.h - a photographed sky behind the scene (docs/LIGHTING.md).
 *
 * Longitude/latitude: the middle of the picture faces -Z, its right half +X. It
 * is only what is seen, in the background and in reflections; sun and ambient
 * light are set as usual.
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

#ifdef __cplusplus
}
#endif
#endif
