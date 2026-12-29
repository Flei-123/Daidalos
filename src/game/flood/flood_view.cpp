// What the renderer draws of rooms and of water seen from inside.
#include "game_flood.hpp"

#include "../game_state.hpp"
#include "../staging.hpp"

#include "dai_underwater.h"

#include <algorithm>
#include <vector>

namespace daigame {
namespace {

dai_water_look look_of(const dai_node_desc &r) {
    return { r.water_color, r.water_deep_color, std::max(r.water_clarity, 0.1f),
             std::max(r.water_motes, 0.0f), std::max(r.water_caustics, 0.0f) };
}

std::vector<dai_water_room> rooms_now() {
    std::vector<dai_water_room> rooms;
    for (const RoomNow &room : state().run.flood.rooms) {
        const dai_node_desc *r = dai_doc_peek(state().doc, room.node);
        if (!r) continue;
        rooms.push_back({ room.lo, room.hi, room.wet ? room.level : room.lo.y, look_of(*r) });
    }
    return rooms;
}

}  // namespace

void apply_underwater(float alpha) {
    State &g = state();
    refresh_rooms();
    const std::vector<dai_water_room> rooms = rooms_now();
    const dai_node_desc *open = g.run.land.water ? dai_doc_peek(g.doc, g.run.land.water) : nullptr;
    if (!open && rooms.empty()) { dai_render_underwater(g.renderer, nullptr); return; }
    dai_underwater_desc d{};
    d.rooms = rooms.data();
    d.room_count = (int)rooms.size();
    if (open) {
        d.open = look_of(*open);
        d.deep_at = open->water_deep_at;
    }
    d.time = (float)land_seconds(since_tick(alpha));
    dai_render_underwater(g.renderer, &d);
}

}  // namespace daigame
