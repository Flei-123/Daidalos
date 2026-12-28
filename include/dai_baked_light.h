/* dai_baked_light.h - light that was computed beforehand (docs/LIGHTING.md).
 *
 * The renderer only shows it: `light.bake` makes it, src/light/ stores it. Two
 * parts, both optional. A light map lights what stands still, texel by texel; a
 * grid of probes lights everything else inside its box. Both replace the flat
 * sky/ground ambient there. The sun and the lamps stay as they are.
 */
#ifndef DAI_BAKED_LIGHT_H
#define DAI_BAKED_LIGHT_H

#include "dai_render.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Where an object sits in the light map. Its mesh needs a second UV set, see
 * dai_vertex_set_light_uv(). */
typedef struct dai_light_rect {
    float    scale[2], offset[2];     /* from the mesh's 0..1 to the page's */
    float    page;
    float    unused[3];               /* the renderer's */
} dai_light_rect;

typedef struct dai_baked_light {
    uint32_t              page_size, pages;   /* square pages, 0 = no light map   */
    const uint32_t       *irradiance;         /* RGB9E5, page after page          */
    const uint8_t        *direction;          /* RGBA8, see baked_light.glsl      */
    const dai_light_rect *rects;              /* named by instance.light_map - 1  */
    uint32_t              rect_count;

    uint32_t     probe_count[3];              /* 0 = no probes                    */
    dai_vec3     probe_origin;
    float        probe_spacing;               /* metres                           */
    const float *probes;                      /* 12 each, x fastest: per colour the
                                               * mean of radiance * x, y, z and the
                                               * mean radiance                    */

    /* Lamp groups: what each group's lamps put into the map and the probes, kept
     * apart so that it can be dimmed. Neither holds what the arrays above hold.
     * Group after group, each laid out like the array it adds to; no direction. */
    uint32_t        group_count;              /* at most DAI_LIGHT_GROUPS         */
    const uint32_t *group_irradiance;
    const float    *group_probes;
} dai_baked_light;

#define DAI_LIGHT_GROUPS 32

/* Copied, stays until changed; NULL goes back to the plain ambient light. */
DAI_API dai_result dai_render_baked_light(dai_renderer *r, const dai_baked_light *light);

/* How bright each group burns, 1 = as baked. Costs a few bytes of upload, so
 * it may be called every frame. New baked light starts with every group at 1. */
DAI_API void dai_render_light_groups(dai_renderer *r, const float *factors, uint32_t count);

/* A mesh in a light map never bends, so its second UV set travels where the
 * joint weights would: the vertex stays as small as it was. */
static inline void dai_vertex_set_light_uv(dai_vertex *v, float light_u, float light_v) {
    v->weights[0] = light_u;
    v->weights[1] = light_v;
}

/* ---- what a baker needs to know ----------------------------------------- */

/* Copies one level of a mesh back out. Ask with NULL arrays for the counts
 * first. Returns 0 when there is no such level. The memory it comes from is slow
 * to read: for tools and loading, never per frame. */
DAI_API int dai_render_mesh_read(dai_renderer *r, dai_mesh m, uint32_t level,
                                 dai_vertex *vertices, uint32_t *vertex_count,
                                 uint32_t *indices, uint32_t *index_count, float *screen_size);

/* A material as one colour: its numbers times the average of its maps. */
typedef struct dai_material_surface {
    dai_vec3 albedo, emissive;                /* linear                           */
    float    metallic, roughness;
    float    coverage;                        /* share that alpha testing leaves  */
    int      cutout;                          /* it is alpha tested               */
    float    transparency, translucency;
    dai_vec3 color;                           /* albedo without its map           */
} dai_material_surface;
DAI_API dai_result dai_render_material_surface(dai_renderer *r, dai_material m, dai_material_surface *out);
/* Its base colour map alone, shrunk to size x size: sRGB, RGBA8, row by row.
 * DAI_ERR_NOT_FOUND for a material whose colour is not in a picture on the UV
 * set; dai_render_material_surface knows that one. Waits for the GPU. */
DAI_API dai_result dai_render_material_picture(dai_renderer *r, dai_material m, uint32_t size, uint8_t *rgba);

#ifdef __cplusplus
}
#endif

#endif
