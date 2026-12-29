#include "game_state.hpp"
#include "staging.hpp"

#include "dai_morph.h"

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
    g.last_frame.drawn = { { g.instances.begin(), g.instances.begin() + count }, g.owners, g.joints, g.face_weights };
    g.last_frame.moment = land_seconds(since_tick(alpha));
}

void show_motion(uint32_t count, float alpha) {
    State &g = state();
    dai_renderer *r = g.renderer;
    daibetween::Drawn &last = g.last_frame.drawn;
    if (smears(g)) {
        const size_t joints = g.joints.size() / MATRIX, faces = g.face_weights.size();
        const bool room = joints + last.joints.size() / MATRIX <= dai_render_max_joints(r) &&
                          faces + last.faces.size() <= dai_render_max_face_weights(r);
        const daibetween::Behind now{ (uint32_t)joints, (uint32_t)faces };
        const std::vector<dai_render_instance> earlier =
            daibetween::earlier(last, g.instances.data(), g.owners, room ? &now : nullptr);
        const double seconds = land_seconds(since_tick(alpha)) - g.last_frame.moment;
        dai_render_motion(r, earlier.data(), count, (float)seconds, g.last_frame.share);
        const std::vector<float> joints_then = std::move(last.joints), faces_then = std::move(last.faces);
        remember_frame(count, alpha);
        if (room) {
            g.joints.insert(g.joints.end(), joints_then.begin(), joints_then.end());
            g.face_weights.insert(g.face_weights.end(), faces_then.begin(), faces_then.end());
        }
    } else {
        last = {};
    }
    if (!g.joints.empty()) dai_render_joints(r, g.joints.data(), (uint32_t)(g.joints.size() / MATRIX));
    dai_render_faces(r, g.face_weights.data(), (uint32_t)g.face_weights.size());
}

}  // namespace daigame
