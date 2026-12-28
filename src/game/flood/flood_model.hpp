// Water between rooms as numbers: no scene, no renderer. Deterministic for equal
// input, so replays fill the same way.
#ifndef DAI_GAME_FLOOD_MODEL_HPP
#define DAI_GAME_FLOOD_MODEL_HPP

#include <vector>

namespace daiflood {

const int OUTSIDE = -1;     // the open water, or nothing where there is none

struct Room {
    double floor = 0, height = 0, area = 0;     // metres, metres, m^2
    double volume = 0;                          // m^3 of water inside
    double level() const { return floor + (area > 0 ? volume / area : 0); }
    double room_left() const { return area * height - volume; }
};

struct Opening {
    int a = OUTSIDE, b = OUTSIDE;       // indices of rooms
    double sill = 0, height = 0, width = 0, open = 0;
    bool has_sea = false;               // open water reaches this place
    double sea = 0;                     // its surface height there
    double flow = 0;                    // m^3/s of the last step, a -> b
};

struct Pump {
    int from = OUTSIDE, to = OUTSIDE;
    double rate = 0;                    // m^3/s; 0 = off
};

void step(std::vector<Room> *rooms, std::vector<Opening> *openings, const std::vector<Pump> &pumps, double dt);

// Newtons by which the water presses the leaf of the opening to one side.
double load(const std::vector<Room> &rooms, const Opening &opening);

}  // namespace daiflood

#endif
