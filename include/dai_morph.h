/*
 * Shapes a mesh can be pushed into: a blink, a smile, an open mouth.
 *
 * Each names the few vertices it moves. The card adds up what a vertex is told
 * by the shapes that are in use, before the joints bend it. A mesh without
 * shapes is drawn by the same pipelines as ever and pays nothing.
 */
#ifndef DAI_MORPH_H
#define DAI_MORPH_H

#include "dai_render.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dai_morph {
    const uint32_t *vertices;   /* which ones it moves, `count` of them         */
    const dai_vec3 *moves;      /* how far, in the mesh's own space             */
    const dai_vec3 *turns;      /* what is added to the normal; NULL = nothing  */
    uint32_t        count;
} dai_morph;

/* Gives a mesh its shapes, in the order dai_render_faces() weighs them. `level`
 * 0 is the mesh, the others its coarser versions. Replaces the ones it had.
 * Returns 0 on failure - see dai_render_last_error. */
DAI_API int dai_render_mesh_morphs(dai_renderer *r, dai_mesh mesh, uint32_t level,
                                   const dai_morph *shapes, uint32_t count);

/* How far each shape is in use, 0..1, for the NEXT frame: the weights of all
 * faces one after the other. An instance points at its first one with
 * face = 1 + index; 0 leaves it at rest. */
DAI_API void     dai_render_faces(dai_renderer *r, const float *weights, uint32_t count);
DAI_API uint32_t dai_render_max_face_weights(dai_renderer *r);

#ifdef __cplusplus
}
#endif

#endif
