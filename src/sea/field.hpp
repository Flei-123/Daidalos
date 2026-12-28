// The moving surface of a sea: where each of its points is at a moment. The picture and
// the simulation read the same numbers.
#ifndef DAI_SEA_FIELD_HPP
#define DAI_SEA_FIELD_HPP

#include "spectrum.hpp"

#include <memory>

namespace daisea {

// Where the points of one tile have gone from their places at rest, in the world's axes.
struct Moved {
    alignas(32) float x[CELLS], y[CELLS], z[CELLS];     // metres
    alignas(32) float rise[CELLS];                      // metres per second upwards
};

struct Moment {
    double seconds = -1;        // none yet
    Moved tile[TILES];
};

struct SurfacePoint {
    float y = 0;                // metres above the level at rest
    float rise = 0;             // metres per second, of the water there
    float drift_x = 0, drift_z = 0;     // metres the water there has gone sideways
};

class Field {
public:
    Field();
    // The same state again costs nothing, another one a few milliseconds.
    void set(const SeaState &state);
    const SeaState &state() const { return state_; }
    // Changes with every set() that changes anything.
    uint32_t revision() const { return revision_; }
    // The last few moments are kept, so asking again is free. Valid until two more.
    const Moment &at(double seconds);

private:
    void move(double seconds, Moment *out);

    static const int KEPT = 3;
    std::unique_ptr<Waves[]> waves_;
    std::unique_ptr<Moment[]> kept_;
    std::unique_ptr<Plane[]> planes_;
    int next_ = 0;
    SeaState state_;
    uint32_t revision_ = 0;
};

// The surface above a place of the world. Waves also push water sideways, so the point
// that is above (x, z) now is looked for.
SurfacePoint surface_at(const Moment &moment, float x, float z);

}  // namespace daisea

#endif
