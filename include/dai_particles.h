/*
 * Daidalos particles.
 *
 * Presentation, not simulation - and that is a design decision, not a
 * shortcut. Sparks, smoke and dust do not belong in the deterministic tick:
 * they would have to be snapshotted, rolled back and re-simulated, which
 * multiplies the cost of every rollback by the number of pretty effects in the
 * frame. They also must not be able to desync a multiplayer session.
 *
 * So particles live here: fed by the same events the audio layer consumes,
 * updated with wall clock delta time, drawn as instanced billboards. A rolled
 * back explosion cancels its sound and its sparks the same way, because both
 * hang off the same cancelled event.
 *
 * When an effect DOES need to affect gameplay (a crate that must actually be
 * pushed), it is not a particle - it is a body.
 *
 * Each emitter owns a seeded RNG, so a replay looks identical even though the
 * particles never touch the simulation.
 */
#ifndef DAI_PARTICLES_H
#define DAI_PARTICLES_H

#include "dai_render.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dai_particles dai_particles;
typedef uint32_t dai_emitter;
#define DAI_INVALID_EMITTER ((dai_emitter)0xFFFFFFFFu)

typedef enum dai_particle_blend {
    DAI_BLEND_ALPHA = 0,   /* a soft dot, or the atlas                      */
    DAI_BLEND_ADD,         /* the same, brightens what is behind: sparks    */
    /* The next three need no atlas. The first two take the light of the scene:
     * sun with its shadows, lamps and surroundings, more of it towards the light. */
    DAI_BLEND_FLAKE,       /* a small dot: snow, dust, drops                */
    DAI_BLEND_SMOKE,       /* a puff with an inside, shades itself and casts a
                              shadow in the sun; colour = what it reflects  */
    DAI_BLEND_FLAME        /* a burning tongue that glows by its heat; colour
                              tints it, above 1 it is brighter              */
} dai_particle_blend;

typedef struct dai_emitter_desc {
    dai_vec3 position;
    dai_vec3 direction;        /* 0,0,0 -> straight up                      */
    float    spread_deg;       /* cone half angle around direction          */
    float    rate;             /* particles per second, 0 -> bursts only    */
    float    lifetime;         /* seconds, 0 -> 1                           */
    float    lifetime_jitter;  /* 0..1, fraction of lifetime                */
    float    speed;
    float    speed_jitter;     /* 0..1                                      */
    float    gravity;          /* multiplier on -9.81 m/s^2                 */
    float    drag;             /* per second velocity damping               */
    float    size_start, size_end;
    dai_vec3 color_start, color_end;
    float    alpha_start, alpha_end;
    float    spin;             /* radians per second                        */
    int      blend;            /* dai_particle_blend                        */
    uint32_t max_particles;    /* 0 -> derived from rate * lifetime         */
    uint32_t atlas_frames;     /* 0/1 -> no atlas animation                 */
    int      atlas_animate;    /* 1 -> walk the frames over the lifetime,
                                  0 -> one random frame per particle        */
    uint32_t seed;
    int      inherit_velocity; /* 1 -> new particles start with emitter velocity */

    /* All of these may stay 0. */
    dai_vec3 box;              /* full size of the space particles start in */
    dai_quat turn;             /* of box and direction, 0,0,0,0 -> none     */
    dai_vec3 wind;             /* m/s; `drag` is how fast it takes them along */
    float    turbulence;       /* m/s, eddies in that wind                  */
    float    eddy_size;        /* metres, 0 -> 1                            */
    float    fade_in;          /* share of the life until alpha is reached  */
    float    stretch;          /* seconds of its way a particle is drawn out over */
    float    softness;         /* metres in front of a surface over which it fades */
    int      collides;         /* 1 -> with what dai_particles_obstacles() finds */
    float    bounce;           /* 0..1, share of the speed an impact leaves */
} dai_emitter_desc;

DAI_API dai_emitter_desc dai_emitter_desc_default(void);

DAI_API dai_particles *dai_particles_create(uint32_t max_particles);
DAI_API void           dai_particles_destroy(dai_particles *p);

DAI_API dai_emitter dai_particles_add(dai_particles *p, const dai_emitter_desc *desc);
DAI_API void        dai_particles_remove(dai_particles *p, dai_emitter e);
DAI_API void        dai_particles_move(dai_particles *p, dai_emitter e, dai_vec3 position);
DAI_API void        dai_particles_enable(dai_particles *p, dai_emitter e, int on);
/* Another description for a running emitter. Living particles take its colours,
 * sizes and forces at once; how they started stays. */
DAI_API void        dai_particles_describe(dai_particles *p, dai_emitter e, const dai_emitter_desc *desc);
/* One off puff: count particles at once, at the emitter's current position. */
DAI_API void        dai_particles_burst(dai_particles *p, dai_emitter e, uint32_t count);
/* Fire and forget burst without keeping an emitter around. */
DAI_API void        dai_particles_burst_at(dai_particles *p, const dai_emitter_desc *desc,
                                           dai_vec3 position, uint32_t count);

/* What particles that collide hit. 1 = there is a surface within `distance` metres. */
typedef int (*dai_particle_ray)(void *user, dai_vec3 from, dai_vec3 direction, float distance,
                                dai_vec3 *point, dai_vec3 *normal);
DAI_API void     dai_particles_obstacles(dai_particles *p, dai_particle_ray ray, void *user);

/* Advances every live particle. dt is wall clock time: this is presentation. */
DAI_API void     dai_particles_update(dai_particles *p, float dt);
DAI_API uint32_t dai_particles_count(const dai_particles *p);
DAI_API uint32_t dai_particles_capacity(const dai_particles *p);
/* Drops everything, e.g. after a rollback cancelled the events that spawned them. */
DAI_API void     dai_particles_clear(dai_particles *p);

/* Writes render instances sorted back to front from the camera, which is what
 * alpha blending needs. Returns how many were written. */
DAI_API uint32_t dai_particles_fill(dai_particles *p, dai_particle *out, uint32_t max, dai_vec3 camera);
/* The same `late` seconds after the last update, before it when negative: for
 * pictures between two ticks. */
DAI_API uint32_t dai_particles_fill_at(dai_particles *p, dai_particle *out, uint32_t max, dai_vec3 camera, float late);

#ifdef __cplusplus
}
#endif

#endif /* DAI_PARTICLES_H */
