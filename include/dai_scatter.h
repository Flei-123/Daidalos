/* Thousands of copies of one model: a forest, a field of boulders.
 *
 * The host hands the places over once; from then on the renderer culls them by
 * cells and picks what each copy is drawn as, for every camera and shadow view
 * of every frame. Nothing is remembered from frame to frame, so a jump to a
 * moment draws what playing up to it draws.
 *
 * Copies stand still and are not seen by rays (docs/RENDERING.md); they are in
 * the water's mirror, in shadows and in reflection probes. */
#ifndef DAI_SCATTER_H
#define DAI_SCATTER_H

#include "dai_render.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dai_scatter_place {
    dai_vec3 position;
    float    yaw;           /* radians                                        */
    float    scale;
    float    tint;          /* multiplies the colour, 1 = as the material says */
    float    width;         /* x and z times this, on top of the scale, 0 -> 1 */
    float    lean_x, lean_z;    /* radians the top leans towards +x and +z     */
} dai_scatter_place;

typedef struct dai_scatter_desc {
    const dai_scatter_place *places;
    uint32_t                 count;
    /* The model. Each part changes to its coarser levels like any instance,
     * a little earlier or later from copy to copy: no line runs through the
     * forest where all of them change. */
    const dai_render_part   *parts;
    uint32_t                 part_count;
    /* What a copy is far away, NULL -> the parts at any distance. */
    const dai_render_part   *far_part;
    /* 0 -> the far part stands as the copy does. Otherwise it always turns its +z to the
     * eye, and its texture has this many views of the model and one more next to each
     * other, view i from 360 / far_views * i degrees around it: the one that fits is
     * shown, and gives way to its neighbour as the eye goes round. */
    uint32_t                 far_views;
    /* Drawn as well when the eye looks down on it, NULL -> nothing. */
    const dai_render_part   *far_top;
    /* What casts its shadow then, NULL -> the coarsest levels of the parts. A
     * shadow map sees no holes in a picture, so a cut out far part cannot. */
    const dai_render_part   *far_caster;
    float                    far_distance;  /* metres from which it is drawn, for a
                                             * copy of scale 1; 0 -> by its size
                                             * in the picture                 */
} dai_scatter_desc;

typedef uint32_t dai_scatter;   /* 0 = none */

/* Everything in `desc` is copied, the meshes and materials stay the host's.
 * 0 on failure, see dai_render_last_error. */
DAI_API dai_scatter dai_render_scatter_create(dai_renderer *r, const dai_scatter_desc *desc);
DAI_API void        dai_render_scatter_destroy(dai_renderer *r, dai_scatter scatter);
/* Copies drawn by the camera of the last frame, and how many of them as their
 * far part. */
DAI_API uint32_t    dai_render_last_scattered(dai_renderer *r, uint32_t *far_ones);

#ifdef __cplusplus
}
#endif

#endif
