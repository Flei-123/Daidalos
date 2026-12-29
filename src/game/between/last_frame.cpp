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

void show_motion(uint32_t count, float alpha) {
    State &g = state();
    daibetween::Drawn &last = g.last_frame.drawn;
    const double moment = land_seconds(since_tick(alpha)), seconds = moment - g.last_frame.moment;
    g.last_frame.moment = moment;
    if (smears(g)) {
        const size_t now = g.joints.size() / MATRIX, both = now + last.joints.size() / MATRIX;
        const bool room = both <= dai_render_max_joints(g.renderer);
        const std::vector<dai_render_instance> earlier =
            daibetween::earlier(last, g.instances.data(), g.owners, room ? (uint32_t)now : daibetween::NO_ROOM);
        dai_render_motion(g.renderer, earlier.data(), count, (float)seconds, g.last_frame.share);
        const daibetween::Drawn was = std::move(last);
        last = { { g.instances.begin(), g.instances.begin() + count }, g.owners, g.joints };
        if (room) g.joints.insert(g.joints.end(), was.joints.begin(), was.joints.end());
    } else {
        last = {};
    }
    if (!g.joints.empty()) dai_render_joints(g.renderer, g.joints.data(), (uint32_t)(g.joints.size() / MATRIX));
}

}  // namespace daigame
