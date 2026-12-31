/* dai_reflection_probes.h - what smooth surfaces reflect (docs/LIGHTING.md).
 *
 * A probe is a box, usually a room, and a picture of its surroundings taken
 * from its middle by the renderer itself. Everything inside the box reflects
 * that picture: sharp when smooth, blurred when rough, and shifted so that a
 * wall shows up where the wall is. Outside every box a surface reflects the
 * plain ambient light.
 */
#ifndef DAI_REFLECTION_PROBES_H
#define DAI_REFLECTION_PROBES_H

#include "dai_render.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DAI_MAX_REFLECTION_PROBES 16

typedef struct dai_reflection_probe {
    dai_vec3 center;        /* the picture is taken here: keep it clear         */
    dai_quat rotation;
    dai_vec3 size;          /* full edge lengths in metres                      */
} dai_reflection_probe;

/* Takes the pictures now, which draws `inst` some dozen times: call it when the
 * scene is loaded or rebuilt, not every frame, and leave out what moves. Sun,
 * lamps, ambient and baked light have to be set. Where boxes overlap the
 * smaller one wins. The resolution follows dai_render_quality(). count 0
 * removes them all. A finished frame is gone afterwards; draw the next one
 * before reading back. */
DAI_API dai_result dai_render_reflection_probes(dai_renderer *r, const dai_reflection_probe *probes, uint32_t count,
                                                const dai_render_instance *inst, uint32_t inst_count);

/* The same for boxes that came or went in a running game: a box that is where
 * it was keeps its picture, only new ones are taken, each drawn once. They are
 * not drawn here but by _step, one cube face per call, and shown when all are
 * done; until then the pictures from before stay. */
DAI_API dai_result dai_render_reflection_probes_update(dai_renderer *r, const dai_reflection_probe *probes,
                                                       uint32_t count, const dai_render_instance *inst,
                                                       uint32_t inst_count);

/* 1 while pictures of an update are still to be taken. */
DAI_API int dai_render_reflection_probes_pending(const dai_renderer *r);

/* Draws one face of them, about one frame of work; call it once per picture
 * while pending. `inst` as for _update. */
DAI_API dai_result dai_render_reflection_probes_step(dai_renderer *r, const dai_render_instance *inst,
                                                     uint32_t inst_count);

#ifdef __cplusplus
}
#endif
#endif
