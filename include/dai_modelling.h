/*
 * Modelling without Blender: a model is a JSON recipe (skeleton, parts,
 * procedural materials, animation clips) and the engine turns it into a
 * skinned, textured glTF. Pure CPU, no renderer, no editor. Format:
 * docs/MODELLING.md.
 *
 * The same recipe always produces the same bytes on the same build.
 */
#ifndef DAI_MODELLING_H
#define DAI_MODELLING_H

#include "daidalos.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Builds the recipe and writes `out_glb`, levels of detail included.
 * Relative .daitex paths in the recipe start at `base_dir` (NULL = the working
 * directory). `report` (optional) receives a JSON summary with a
 * mesh check per part; release it with dai_modelling_free. */
DAI_API dai_result dai_modelling_build(const char *recipe, size_t recipe_len, const char *base_dir,
                                       const char *out_glb, char **report, char *err, size_t err_len);

/* Mesh check of any .glb, the engine's own or an imported one: holes, non
 * manifold edges, triangle count and stretched UVs, each with a location. */
DAI_API dai_result dai_modelling_check_file(const char *glb_path, char **report, char *err, size_t err_len);

DAI_API void dai_modelling_free(char *report);

#ifdef __cplusplus
}
#endif

#endif
