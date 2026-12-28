/* Daidalos - decals: blood, rust, signs, footprints laid on whatever is there.
 *
 * A decal is a box in the world that puts a material on every surface inside it, from
 * its +z side along -z. Colour, roughness, metal and relief come from the material; the
 * alpha of its base colour map says where it covers. Later ones lie on top.
 *
 * Lit like the surface they are on, and paid for by the pixels they cover. Rays and
 * baked light do not see them. */
#ifndef DAI_DECALS_H
#define DAI_DECALS_H

#include "dai_render.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DAI_MAX_DECALS 1024

typedef struct dai_decal {
    dai_vec3     position;      /* the middle of the box                          */
    dai_quat     rotation;      /* the picture stands in its x-y plane, seen from +z */
    dai_vec3     half_extent;   /* metres: width, height, depth, at most 20 each;
                                 * a width below 0 mirrors the picture            */
    dai_material material;
    dai_vec3     color;         /* times that of the material                     */
    float        opacity;       /* 0..1                                           */
    uint32_t     group;         /* only on instances with this decal_group; 0 = the
                                 * world, everything that does not move           */
} dai_decal;

/* All of them, copied; they stay until the next call. More than DAI_MAX_DECALS are
 * dropped from the front, the oldest. */
DAI_API void dai_render_decals(dai_renderer *r, const dai_decal *decals, uint32_t count);

#ifdef __cplusplus
}
#endif
#endif
