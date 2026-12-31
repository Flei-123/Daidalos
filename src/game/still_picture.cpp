#include "still_picture.hpp"

#include "game_state.hpp"

#include <cstring>

namespace daigame {
namespace {

// Averaging antialiasing has forgotten the movement by then, and a mirror has all its sides.
constexpr int FRAMES_TO_REST = 24;

bool same(const Camera &a, const Camera &b) {
    const auto at = [](const dai_vec3 &p, const dai_vec3 &q) { return p.x == q.x && p.y == q.y && p.z == q.z; };
    return at(a.eye, b.eye) && at(a.look, b.look) && a.fov == b.fov && a.roll == b.roll && a.shift == b.shift &&
           a.near_plane == b.near_plane && a.far_plane == b.far_plane;
}

bool unchanged(const StillPicture &a, const StillPicture &b) {
    return a.document == b.document && same(a.camera, b.camera) && a.effects == b.effects && a.language == b.language &&
           !std::memcmp(&a.look, &b.look, sizeof(a.look));
}

}  // namespace

bool draw_over_still(const Camera &camera) {
    State &g = state();
    StillPicture &still = g.still;
    still.shown = false;
    if (!g.run.paused || !g.doc || g.sync_changed) {
        still.drawn = 0;
        return false;
    }
    StillPicture now;
    now.document = dai_doc_revision(g.doc);
    now.camera = camera;
    now.effects = wanted_effects();
    now.language = current_language();
    now.look = g.fx;
    now.drawn = unchanged(still, now) ? still.drawn : 0;
    still = now;
    if (still.drawn++ < FRAMES_TO_REST) return false;
    draw_ui(lay_out_ui(DAI_INVALID_NODE, (float)dai_render_width(g.renderer), (float)dai_render_height(g.renderer)));
    still.shown = dai_render_kept_frame(g.renderer) == DAI_OK;
    if (!still.shown) still.drawn = 0;      // resized, for one
    return still.shown;
}

bool shows_still() { return state().still.shown; }

}  // namespace daigame
