// What flies off where two things touch: a table per material, thrown into the
// one particle system of the run.
#include "touch.hpp"

#include "../game_state.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

struct Spray {
    Matter matter;
    int blend;
    float min_speed;                    // m/s below which nothing comes off
    float grains;                       // at full strength
    float speed, life, gravity, drag, size_start, size_end, stretch;
    dai_vec3 color;
    float alpha;
};

const Spray SPRAYS[] = {
    // matter       blend           min  grains speed  life  grav  drag  size       stretch  colour
    { Matter::METAL, DAI_BLEND_ADD,   1.5f, 60, 4.5f, 0.6f, 0.8f, 0.4f, 0.02f, 0.006f, 0.05f, { 9.0f, 3.6f, 0.7f }, 1.0f },
    { Matter::WOOD,  DAI_BLEND_ALPHA, 1.2f, 30, 3.0f, 0.9f, 1.0f, 0.6f, 0.035f, 0.025f, 0.02f, { 0.30f, 0.18f, 0.08f }, 1.0f },
    { Matter::STONE, DAI_BLEND_SMOKE, 1.0f, 10, 1.2f, 1.1f, 0.0f, 2.5f, 0.12f, 0.55f, 0.0f, { 0.40f, 0.39f, 0.37f }, 0.35f },
    { Matter::EARTH, DAI_BLEND_SMOKE, 0.7f, 16, 1.6f, 1.4f, 0.05f, 2.5f, 0.18f, 0.9f, 0.0f, { 0.25f, 0.18f, 0.11f }, 0.45f },
    { Matter::SNOW,  DAI_BLEND_SMOKE, 0.7f, 20, 2.0f, 1.2f, 0.15f, 2.8f, 0.16f, 0.8f, 0.0f, { 0.85f, 0.9f, 1.0f }, 0.35f },
    { Matter::SNOW,  DAI_BLEND_FLAKE, 0.9f, 70, 3.5f, 1.0f, 1.0f, 0.5f, 0.06f, 0.035f, 0.005f, { 0.75f, 0.78f, 0.85f }, 1.0f },
    { Matter::RUBBER, DAI_BLEND_SMOKE, 1.0f, 18, 0.9f, 2.2f, -0.02f, 1.8f, 0.30f, 1.9f, 0.0f, { 0.72f, 0.73f, 0.75f }, 0.22f },
};

const float HEAVIEST = 12.0f;
const float MOST_GRAINS = 1500.0f;     // one touch must not empty the pool of the whole scene
const float THROWN = 0.6f;              // of the speed of a hit, what the hardest thrown grains leave with

float speed_of(const Spray &spray, const Touch &t) {
    const float usual = spray.speed * (0.5f + t.strength);
    return t.kind == TouchKind::HIT && spray.blend != DAI_BLEND_SMOKE ? std::max(usual, THROWN * t.speed) : usual;
}

dai_emitter_desc describe(const Spray &spray, const Touch &t) {
    dai_emitter_desc d = dai_emitter_desc_default();
    d.direction = { 0, 1, 0 };
    d.spread_deg = 70;
    d.blend = spray.blend;
    d.lifetime = spray.life;
    d.lifetime_jitter = 0.5f;
    d.speed = speed_of(spray, t);
    d.speed_jitter = 0.7f;
    d.gravity = spray.gravity;
    d.drag = spray.drag;
    d.size_start = spray.size_start;
    d.size_end = spray.size_end;
    d.color_start = d.color_end = spray.color;
    d.alpha_start = spray.alpha;
    d.stretch = spray.stretch;
    d.softness = 0.2f;
    d.collides = spray.blend != DAI_BLEND_SMOKE;
    d.bounce = 0.3f;
    d.box = { 0.15f, 0.05f, 0.15f };
    d.seed = (uint32_t)(++state().run.touch.bursts) * 2654435761u + state().options.seed;
    return d;
}

// A crate drops with some 300 Ns, a car that falls off its rails with a hundred times that.
float heaviness_of(const Touch &t) {
    return t.kind == TouchKind::HIT ? std::min(std::sqrt(std::max(t.impulse / 300.0f, 1.0f)), HEAVIEST) : 1.0f;
}

uint32_t grains_of(const Spray &spray, const Touch &t) {
    const float share = t.kind == TouchKind::HIT ? t.strength : 0.25f * t.strength;
    return (uint32_t)std::min(spray.grains * share * heaviness_of(t) * t.effect, MOST_GRAINS);
}

}  // namespace

void expect_touch_effects() {
    State &g = state();
    if (!g.renderer || !g.feel.particles) return;
    for (dai_node n : all_nodes(g.doc)) {
        const dai_node_desc *record = dai_doc_peek(g.doc, n);
        if (!record || record->motion != DAI_DYNAMIC) continue;
        for (const Spray &spray : SPRAYS) dai_render_particles_expect(g.renderer, spray.blend);
        return;
    }
}

void burst_touches(const std::vector<Touch> &touches) {
    if (!state().feel.particles) return;
    for (const Touch &t : touches)
        for (const Spray &spray : SPRAYS) {
            if (spray.matter != t.matter || t.effect <= 0 || t.speed < spray.min_speed) continue;
            const uint32_t count = grains_of(spray, t);
            if (!count) continue;
            const dai_emitter_desc desc = describe(spray, t);
            dai_particles_burst_at(particles(), &desc, t.point, count);
        }
}

}  // namespace daigame
