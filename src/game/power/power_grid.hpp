// The power grid as plain data: generators and fuses feed branches, consumers
// draw from them. No document, no scripts, no clock: the same calls give the
// same state, which is what saves, replays and rewinding need.
#ifndef DAI_GAME_POWER_GRID_HPP
#define DAI_GAME_POWER_GRID_HPP

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace daipower {

struct Part {
    uint32_t id = 0;
    std::string name, from;             // `from` names the feeding part
    float supply = 0, fuse = 0;         // watts it can pass on, 0 = no limit
    float load = 0;                     // watts it takes itself
    bool  off = false, emergency = false;
    // in ticks, the caller converts from seconds
    int64_t battery = 0, delay = 0, start = 0;
};

// What a part remembers from tick to tick.
struct Memory {
    bool    known = false, tripped = false, powered = false;
    int64_t lost = 0;                   // ticks since the feed went
    int64_t drained = 0;                // of the battery
    int64_t charging = 0;               // ticks towards the next one given back
    int64_t starting = 0;               // ticks of flicker left
    float   demand = 0;                 // watts drawn through it in the last tick
};

using Memories = std::map<uint32_t, Memory>;

/* One tick. Trips what is overloaded, the fuse deepest down first, so a branch
 * fuse saves the generator. Returns the parts whose `powered` changed; parts seen
 * for the first time do not count as a change and do not flicker. */
std::vector<uint32_t> advance(const std::vector<Part> &parts, Memories *memories);

// 0 = dark, 1 = full; in between while a part starts up. `tick` picks the pattern.
float level(const Memory &memory, uint32_t id, int64_t tick);

}  // namespace daipower

#endif
