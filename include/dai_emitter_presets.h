/* Emitters to begin with: what `scene.add kind=fire` and its siblings write into the
 * emitter fields of a node (dai_doc.h). A preset is numbers and nothing else, so a
 * scene that began with one can change all of it. */
#ifndef DAI_EMITTER_PRESETS_H
#define DAI_EMITTER_PRESETS_H

#include "dai_doc.h"

#include <cmath>
#include <cstdio>
#include <cstring>

struct dai_emitter_preset {
    const char *name, *look;
    dai_vec3 box;                                   /* where it starts if nobody says     */
    float rate, life, life_jitter;
    float speed, speed_jitter, spread, gravity, drag;
    dai_vec3 wind;
    float turbulence, eddy;
    float size_start, size_end;
    dai_vec3 color_start, color_end;
    float alpha_start, alpha_end, fade_in, glow;
    float spin, stretch, softness;
    int   collide;
    float bounce, warmup;
    float flicker;                                  /* > 0: the node is a lamp, too      */
    int   grows;                                    /* its particles grow with the size, */
};                                                  /* else there are more of them       */

/* The first one is also what an emitter is before anything is said about it. Scene
 * files leave out what equals that, so its numbers are part of the file format. */
inline constexpr dai_emitter_preset DAI_EMITTER_PRESETS[] = {
    { "smoke", "smoke", { 1, 0, 1 }, 14, 6, 0.2f, 1.0f, 0.3f, 12, -0.03f, 0.35f, { 0, 0.5f, 0 }, 0.45f, 1.6f,
      0.9f, 3.4f, { 0.42f, 0.42f, 0.43f }, { 0.55f, 0.55f, 0.56f }, 0.5f, 0, 0.12f, 1, 0.25f, 0, 0.5f, 0, 0, 6, 0, 1 },
    { "fire", "flame", { 1, 0, 1 }, 9, 0.95f, 0.25f, 0.6f, 0.35f, 5, -0.06f, 0.5f, { 0, 0, 0 }, 0.15f, 0.8f,
      1.25f, 0.75f, { 1, 1, 1 }, { 1, 0.45f, 0.3f }, 1, 0, 0.2f, 2, 0, 0.6f, 0.15f, 0, 0, 1, 0.45f, 1 },
    { "sparks", "spark", { 1, 0, 1 }, 30, 1.8f, 0.45f, 2.6f, 0.5f, 40, 0.6f, 0.4f, { 0, 1.2f, 0 }, 1.6f, 1.2f,
      0.022f, 0.01f, { 1, 0.42f, 0.1f }, { 1, 0.16f, 0.02f }, 1, 0.4f, 0, 22, 0, 0.03f, 0, 1, 0.35f, 2, 0, 0 },
    { "snow", "flake", { 8, 4, 8 }, 200, 6, 0.3f, 0.2f, 0.5f, 60, 0.02f, 1.2f, { 0.25f, -0.9f, 0 }, 0.45f, 1.8f,
      0.022f, 0.022f, { 0.9f, 0.92f, 0.95f }, { 0.9f, 0.92f, 0.95f }, 1, 1, 0.08f, 1, 0, 0, 0, 1, 0, 6, 0, 0 },
    { "dust", "smoke", { 1, 0, 1 }, 10, 3, 0.3f, 0.5f, 0.5f, 60, 0.02f, 0.9f, { 0, 0.1f, 0 }, 0.35f, 1.0f,
      0.6f, 2.2f, { 0.55f, 0.50f, 0.42f }, { 0.55f, 0.50f, 0.42f }, 0.22f, 0, 0.15f, 1, 0.3f, 0, 0.4f, 0, 0, 3, 0, 1 },
    /* water under pressure: heavy drops and mist that fall and hit what is below */
    { "jet", "smoke", { 0.1f, 0, 0.1f }, 500, 0.8f, 0.2f, 4.0f, 0.15f, 3, 1.0f, 0.15f, { 0, 0, 0 }, 0.1f, 0.3f,
      0.07f, 0.25f, { 0.75f, 0.84f, 0.88f }, { 0.85f, 0.9f, 0.93f }, 0.85f, 0, 0.02f, 1, 0, 0.03f, 0.15f, 1, 0.1f, 0.5f, 0, 0 },
};

inline const dai_emitter_preset *dai_emitter_preset_named(const char *name) {
    for (const dai_emitter_preset &p : DAI_EMITTER_PRESETS)
        if (!std::strcmp(p.name, name)) return &p;
    return nullptr;
}

/* `size`: the box it starts in, metres. A larger fire has larger flames that rise faster,
 * as they do; more snow is more flakes of the same kind. */
inline void dai_emitter_preset_apply(const dai_emitter_preset &p, dai_vec3 size, dai_node_desc *r) {
    const float wide = std::fmax(std::fmax(size.x, size.z), 0.05f) / p.box.x;
    const float grown = p.grows ? wide : 1.0f, faster = std::sqrt(grown);
    const bool drawn_out = p.stretch > 0.1f;                        /* flames get taller, not older */
    const float more = p.grows ? 1.0f : std::fmax(size.x, 0.1f) * std::fmax(size.z, 0.1f) / (p.box.x * p.box.z);
    r->emitter = 1;
    std::snprintf(r->emitter_look, sizeof(r->emitter_look), "%s", p.look);
    r->emitter_box = size;
    r->emitter_rate = p.rate * more;
    r->emitter_life = p.life * (drawn_out ? 1.0f : faster);
    r->emitter_life_jitter = p.life_jitter;
    r->emitter_speed = p.speed * faster;
    r->emitter_speed_jitter = p.speed_jitter;
    r->emitter_spread = p.spread;
    r->emitter_gravity = p.gravity;
    r->emitter_drag = p.drag / faster;
    r->emitter_wind = { p.wind.x * faster, p.wind.y * faster, p.wind.z * faster };
    r->emitter_turbulence = p.turbulence * faster;
    r->emitter_eddy = p.eddy * grown;
    r->emitter_size_start = p.size_start * grown;
    r->emitter_size_end = p.size_end * grown;
    r->emitter_color_start = p.color_start;
    r->emitter_color_end = p.color_end;
    r->emitter_alpha_start = p.alpha_start;
    r->emitter_alpha_end = p.alpha_end;
    r->emitter_fade_in = p.fade_in;
    r->emitter_glow = p.glow;
    r->emitter_spin = p.spin / faster;
    r->emitter_stretch = p.stretch * (drawn_out ? faster : 1.0f);
    r->emitter_softness = p.softness * grown;
    r->emitter_collide = p.collide;
    r->emitter_bounce = p.bounce;
    r->emitter_warmup = p.warmup * (drawn_out ? 1.0f : faster);
    if (p.flicker <= 0) return;
    r->light = 1;
    r->light_color = { 1.0f, 0.42f, 0.13f };
    r->light_intensity = 6.0f * wide * wide;
    r->light_range = 14.0f * faster;
    r->light_flicker = p.flicker;
    r->light_shadow = 1;                                            /* or it shines through walls */
}

#endif
