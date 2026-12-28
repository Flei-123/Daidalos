// Which waves a wind raises: how high each one is, which way it goes, how fast it turns.
#ifndef DAI_SEA_SPECTRUM_HPP
#define DAI_SEA_SPECTRUM_HPP

#include "fft.hpp"

#include <cstdint>

namespace daisea {

// The sea is the sum of three squares that repeat, each with waves of its own lengths.
// They are turned against each other and no size is a multiple of another, so the sum
// does not repeat within sight.
struct Tile {
    float metres;               // side of the square
    float turn;                 // radians against the world
    float longest, shortest;    // metres of the waves in it
};
const int TILES = 3;
extern const Tile TILE[TILES];

struct SeaState {
    float height = 0;           // metres between trough and crest of the higher waves ("significant"), 0 = flat
    float length = 0;           // metres from crest to crest of the waves that carry most
    float toward_x = 0, toward_z = 1;   // the way the wind blows, any length
    uint32_t seed = 1;
    bool operator==(const SeaState &o) const {
        return height == o.height && length == o.length && toward_x == o.toward_x && toward_z == o.toward_z &&
               seed == o.seed;
    }
};

// Waves of one tile, laid out as to_places() wants them.
struct Waves {
    alignas(32) float re[CELLS], im[CELLS];     // height and phase at second 0
    alignas(32) float way_x[CELLS], way_z[CELLS];   // unit vector in the tile's own axes
    alignas(32) double rounds[CELLS];           // per second
};

// What does not depend on the wind. Called once per tile and seed.
void lay_out_waves(int tile, Waves *out);
// Heights for a state of the sea: the same waves, higher or lower, so a rising wind
// makes them grow and does not replace them.
void raise_waves(const SeaState &state, Waves waves[TILES]);

}  // namespace daisea

#endif
