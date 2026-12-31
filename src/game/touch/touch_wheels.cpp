// Tyres as touches: a wheel has no contact of its own in the physics, its vehicle feels for
// the ground. The effect follows the power lost there, so ice gives no smoke and a light wheel little.
#include "touch.hpp"

#include "../game_state.hpp"
#include "dai_vehicle.h"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const uint64_t EVERY_TICKS = 3;
const float FULL_POWER = 45000.0f;      // watts lost in the tyre that make the thickest cloud
const float LOOSE_SPEED = 5.0f;         // m/s from which rolling alone throws up loose ground
const float LOOSE_FULL = 30.0f;

float grip_of(dai_node ground) {
    dai_node_desc r{};
    dai_surface surface{};
    const dai_node node = ground ? ground : state().run.land.terrain;
    if (!node || dai_doc_get(state().doc, node, &r) != DAI_OK || !dai_surface_preset(r.surface, &surface)) return 1.0f;
    return surface.tire_grip;
}

bool wheel_touch(dai_node car, float speed, const dai_wheel_state &wheel, Touch *t) {
    if (!wheel.contact) return false;
    t->kind = TouchKind::SLIDE;
    t->a = car;
    t->b = wheel.ground != DAI_INVALID_BODY ? dai_doc_sync_node_of_body(state().sync, wheel.ground) : DAI_INVALID_NODE;
    allow_touch(t);
    if (t->effect <= 0) return false;
    const Matter ground = matter_of_node(t->b);
    const bool loose = ground == Matter::EARTH || ground == Matter::SNOW;
    const float slip = wheel.sliding ? std::hypot(wheel.slip, wheel.side_slip) : 0.0f;
    t->matter = loose ? ground : Matter::RUBBER;
    t->sound = 0;       // a skid is one long sound, not many short ones: kit.drive
    t->strength = grip_of(t->b) * wheel.load * slip / FULL_POWER;
    if (loose) t->strength = std::max(t->strength, (speed - LOOSE_SPEED) / LOOSE_FULL);
    t->strength = std::min(t->strength, 1.0f);
    t->speed = std::max(slip, loose ? speed : 0.0f);
    return t->strength > 0;
}

}  // namespace

std::vector<Touch> wheel_touches() {
    std::vector<Touch> out;
    State &g = state();
    if (run_tick() % EVERY_TICKS || !g.feel.particles) return out;
    for (dai_node n : all_nodes(g.doc)) {
        const dai_vehicle vehicle = dai_doc_sync_vehicle(g.sync, n);
        dai_vehicle_state car{};
        if (vehicle == DAI_INVALID_VEHICLE || dai_vehicle_get_state(g.world, vehicle, &car) != DAI_OK) continue;
        for (uint32_t i = 0; i < car.wheel_count; ++i) {
            dai_wheel_state wheel{};
            Touch t;
            if (dai_vehicle_get_wheel(g.world, vehicle, i, &wheel) != DAI_OK || !wheel_touch(n, std::fabs(car.speed), wheel, &t)) continue;
            t.point = { wheel.position.x, wheel.position.y - wheel.radius, wheel.position.z };
            out.push_back(t);
        }
    }
    return out;
}

}  // namespace daigame
