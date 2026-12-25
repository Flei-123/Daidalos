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
} dai_ray_filter;

/* The nearest hit that passes `filter` (null = everything, like dai_raycast). */
DAI_API int dai_raycast_filtered(dai_world *w, dai_vec3 from, dai_vec3 dir, float max_distance,
                                 const dai_ray_filter *filter, dai_ray_hit *out);

#ifdef __cplusplus
}
#endif

#endif /* DAI_QUERY_H */
