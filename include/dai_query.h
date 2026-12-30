/* World queries with a filter. Kept apart from daidalos.h: dai_raycast() is
 * this with no filter. */
#ifndef DAI_QUERY_H
#define DAI_QUERY_H

#include "daidalos.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dai_ray_filter {
    const dai_body *ignore;     /* bodies the ray passes through, e.g. the caster's own */
    uint32_t ignore_count;
    int skip_sensors;           /* 1: triggers do not stop the ray */
    int skip_dynamic;           /* 1: neither does what physics pushes about */
} dai_ray_filter;

/* What a body is, as far as standing on it or riding with it is concerned. */
typedef struct dai_body_info {
    dai_vec3 half_extent;       /* of the box around the shape, about the body origin */
    float round_radius;         /* of a round underside (capsule, sphere), else 0 */
    int      motion;            /* dai_motion */
    uint32_t frozen;            /* dai_freeze mask */
    int      sensor;
} dai_body_info;

/* 1 = filled. */
DAI_API int dai_body_get_info(dai_world *w, dai_body b, dai_body_info *out);

/* The nearest hit that passes `filter` (null = everything, like dai_raycast). */
DAI_API int dai_raycast_filtered(dai_world *w, dai_vec3 from, dai_vec3 dir, float max_distance,
                                 const dai_ray_filter *filter, dai_ray_hit *out);

/* One primitive of a body; a compound gives one per part. */
typedef struct dai_solid {
    int      shape;             /* dai_shape, never DAI_SHAPE_COMPOUND */
    dai_vec3 half_extent;       /* as dai_compound_part has it */
    dai_vec3 position;
    dai_quat rotation;
    dai_body body;
} dai_solid;

/* The primitives that may come within `reach` of `center`, of the bodies `filter` lets
 * through, in body order. Answers how many were written, at most `max`. */
DAI_API uint32_t dai_solids_near(dai_world *w, dai_vec3 center, float reach, const dai_ray_filter *filter,
                                 dai_solid *out, uint32_t max);

/* Height of the terrain under (x, z). 0: no terrain there. */
DAI_API int dai_terrain_height(dai_world *w, float x, float z, float *height);

#ifdef __cplusplus
}
#endif

#endif /* DAI_QUERY_H */
