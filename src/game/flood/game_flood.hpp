// Rooms, openings and pumps of the running scene (docs/DIVING.md), and the one
// answer to "is there water at this place": rooms first, then the open water.
#ifndef DAI_GAME_FLOOD_HPP
#define DAI_GAME_FLOOD_HPP

#include "dai_doc.h"

#include <cstdint>
#include <map>
#include <vector>

namespace daigame {

struct RoomNow {
    dai_node node = 0;
    dai_vec3 lo{}, hi{};        // the box in the world, axis aligned
    float level = 0;            // world height of its water
    bool wet = false;
};

struct OpeningNow {
    float flow = 0;             // m^3/s, a -> b
    float load = 0;             // newtons
    bool held = false;          // shut and the water will not let it move
};

// Everything that starts over with a run.
struct FloodRun {
    std::map<dai_node, double> volume;          // m^3 per room
    std::map<dai_node, OpeningNow> openings;
    std::vector<RoomNow> rooms;
    bool under = false;                         // the camera, for the sound
};

void update_flood(double dt);
// The boxes where their nodes are now, without a tick passing.
void refresh_rooms();
// The surface of the water a place belongs to; false: dry there. A room keeps
// the open water out, also when it is empty.
bool water_surface_at(dai_vec3 place, float *y);
// Metres the place is below the surface; negative: above it. false: no water.
bool water_depth_at(dai_vec3 place, float *depth);
const RoomNow *room_at(dai_vec3 place);
void set_room_water(dai_node room, float metres);
float room_water(dai_node room);
// Hands rooms and the look under water to the renderer.
void apply_underwater(float alpha);
// Mixes the water into the run's checksum.
void flood_digest(uint64_t *hash);

}  // namespace daigame

#endif
