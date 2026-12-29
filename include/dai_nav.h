/*
 * Walkable ground and paths over a world's collision: static bodies and the
 * terrain are baked into a layered grid, kinematic bodies (doors, lifts) block
 * it where they are right now. Paths are a function of the world's state only.
 */
#ifndef DAI_NAV_H
#define DAI_NAV_H

#include "daidalos.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dai_nav dai_nav;

typedef struct dai_nav_settings {
    float cell_size;        /* metres, the resolution of the grid            */
    float agent_radius;     /* paths keep this far from walls and ledges     */
    float agent_height;     /* lower gaps are closed                         */
    float max_step;         /* highest ledge walked up or down               */
    float max_slope_deg;    /* steepest walkable surface                     */
    dai_vec3 bounds_min;    /* area to cover; min >= max on x: everything.   */
    dai_vec3 bounds_max;    /* min.y < max.y: only floors in that height     */
} dai_nav_settings;
DAI_API dai_nav_settings dai_nav_settings_default(void);

/* How a body counts. AUTO: static is ground and wall, kinematic an obstacle,
 * dynamic (characters, crates) and sensors are not seen. */
typedef enum dai_nav_role { DAI_NAV_AUTO = 0, DAI_NAV_OBSTACLE, DAI_NAV_IGNORE } dai_nav_role;

typedef enum dai_nav_result {
    DAI_NAV_NONE = 0,       /* no walkable ground near the start             */
    DAI_NAV_COMPLETE,       /* the path ends at the goal                     */
    DAI_NAV_PARTIAL         /* it ends at the reachable point nearest to it  */
} dai_nav_result;

typedef struct dai_nav_stats {
    uint32_t columns_x, columns_z, nodes, blocked, builds;
    float cell_size;        /* may be coarser than asked for in huge areas   */
    float build_ms;         /* the last bake                                 */
    dai_vec3 bounds_min, bounds_max;
} dai_nav_stats;

/* A way the grid does not have: a ladder, a duct, a jump (kinds: src/nav/way_kinds.hpp).
 * Both ends must lie on walkable ground within 2 m, else the link is not used. */
typedef struct dai_nav_link {
    dai_vec3 from, to;
    float    length;        /* metres along the way                          */
    uint32_t kind;          /* index into the way kinds                      */
    float    height;        /* room inside: taller agents cannot; 0 = any    */
    uint32_t id;            /* the caller's own, >= 1                        */
    int      one_way;       /* 1 = only from `from` to `to`                  */
} dai_nav_link;

/* Who asks: which kinds it may use (bit = kind index) and how tall it is. */
typedef struct dai_nav_agent {
    uint32_t can;
    float    height;        /* 0 = fits everywhere                           */
} dai_nav_agent;

typedef struct dai_nav_step {
    dai_vec3 point;
    int32_t  link;          /* how to get there: 0 walk, id of a link, -id backwards */
} dai_nav_step;

/* The world must outlive the nav. Baking happens on the first question and
 * again whenever the static geometry or the settings changed. */
DAI_API dai_nav *dai_nav_create(dai_world *world);
DAI_API void     dai_nav_destroy(dai_nav *nav);
DAI_API void     dai_nav_configure(dai_nav *nav, const dai_nav_settings *settings);
DAI_API void     dai_nav_set_role(dai_nav *nav, dai_body body, dai_nav_role role);

/* Waypoints after `from`, at most `max`; *count is how many the path has. */
DAI_API dai_nav_result dai_nav_path(dai_nav *nav, dai_vec3 from, dai_vec3 to,
                                    dai_vec3 *points, uint32_t max, uint32_t *count);
DAI_API void     dai_nav_set_links(dai_nav *nav, const dai_nav_link *links, uint32_t count);
/* dai_nav_path with links. The start of a link is a step of its own, so the walker
 * stands there before it takes the link. `agent` NULL: walking only. */
DAI_API dai_nav_result dai_nav_route(dai_nav *nav, dai_vec3 from, dai_vec3 to, const dai_nav_agent *agent,
                                     dai_nav_step *steps, uint32_t max, uint32_t *count);
/* A way on a floor that moves. parts[0] is the floor, the others stand on it (walls);
 * the grid is baked in the floor's own frame and kept, so turning costs nothing.
 * Points are in world space as the floor is now. */
DAI_API dai_nav_result dai_nav_floor_path(dai_nav *nav, const dai_body *parts, uint32_t part_count,
                                          dai_vec3 from, dai_vec3 to, dai_vec3 *points, uint32_t max,
                                          uint32_t *count);
/* The walkable, unblocked point nearest to p; 0 if there is none within 2 m. */
DAI_API int      dai_nav_nearest(dai_nav *nav, dai_vec3 p, dai_vec3 *out);

/* The point nearest to `to`, at most `distance` metres beside it, that can be
 * walked to from `from`; 0 if there is none. Many questions about one `from`
 * cost little more than one, unlike dai_nav_path, whose search for a goal that
 * is shut off looks at everything there is. */
DAI_API int      dai_nav_reach(dai_nav *nav, dai_vec3 from, dai_vec3 to, float distance, dai_vec3 *out);

DAI_API void     dai_nav_info(dai_nav *nav, dai_nav_stats *out);
/* Equal for equal ground and equal obstacle positions. */
DAI_API uint64_t dai_nav_checksum(dai_nav *nav);
/* Every walkable point, for checks by data; returns how many there are. */
DAI_API uint32_t dai_nav_points(dai_nav *nav, dai_vec3 *out, uint8_t *blocked, uint32_t max);
/* A map seen from above, one pixel per cell (+x right, +z down): ground grey by
 * height, blocked red, nothing black, `path` yellow. rgba holds
 * columns_x * columns_z * 4 bytes. */
DAI_API void     dai_nav_paint(dai_nav *nav, const dai_vec3 *path, uint32_t path_count, uint8_t *rgba);

#ifdef __cplusplus
}
#endif

#endif /* DAI_NAV_H */
