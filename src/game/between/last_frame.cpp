#include "game_state.hpp"
#include "staging.hpp"

namespace daigame {
namespace {

const size_t MATRIX = 16;

bool smears(const State &g) {
    const dai_effects &fx = g.effects.resolved;
    return g.last_frame.share >= 0 || (fx.enabled && fx.motion_blur > 0);
}

}  // namespace

void open_shutter(float share) { state().last_frame.share = share; }

void remember_frame(uint32_t count, float alpha) {
    State &g = state();
    g.last_frame.drawn = { { g.instances.begin(), g.instances.begin() + count }, g.owners, g.joints };
    g.last_frame.moment = land_seconds(since_tick(alpha));
}

void show_motion(uint32_t count, float alpha) {
    State &g = state();
    daibetween::Drawn &last = g.last_frame.drawn;
    if (smears(g)) {
        const size_t now = g.joints.size() / MATRIX, both = now + last.joints.size() / MATRIX;
        const bool room = both <= dai_render_max_joints(g.renderer);
        const std::vector<dai_render_instance> earlier =
            daibetween::earlier(last, g.instances.data(), g.owners, room ? (uint32_t)now : daibetween::NO_ROOM);
        const double seconds = land_seconds(since_tick(alpha)) - g.last_frame.moment;
        dai_render_motion(g.renderer, earlier.data(), count, (float)seconds, g.last_frame.share);
        const std::vector<float> joints_then = std::move(last.joints);
        remember_frame(count, alpha);
        if (room) g.joints.insert(g.joints.end(), joints_then.begin(), joints_then.end());
    } else {
        last = {};
    }
    if (!g.joints.empty()) dai_render_joints(g.renderer, g.joints.data(), (uint32_t)(g.joints.size() / MATRIX));
}

}  // namespace daigame
