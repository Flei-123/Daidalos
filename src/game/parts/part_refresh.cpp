// What the session derives from the node list and has to look at again once a
// part has come or gone.
#include "part_refresh.hpp"
#include "../game_state.hpp"

#include <climits>

namespace daigame {

void refresh_after_parts(bool reflections_changed) {
    State &g = state();
    dai_doc_sync_apply(g.sync);
    g.sync_changed = true;
    g.materials.stale = true;
    g.lights.frame = 0;             // the lamp list is rescanned on the next picture
    g.run.power.scanned = -1;
    g.run.eyes.scanned = -1;
    rebuild_reverb_zones();
    g.emitters_seen_among = UINT_MAX;
    expect_touch_effects();
    if (reflections_changed) g.reflections.boxes_changed = true;
}

}  // namespace daigame
