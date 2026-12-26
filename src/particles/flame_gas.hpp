// A two-dimensional fire: gas from a burning strip at the bottom, driven by its own lift.
// The air moves on a coarse grid, what it carries lies on one FINER times as fine: flames
// are sharp where they end, and the motion that tears them is not.
#ifndef DAI_PARTICLES_FLAME_GAS_HPP
#define DAI_PARTICLES_FLAME_GAS_HPP

#include "lattice_noise.hpp"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace daiparticles {

struct Field {
    int width, height;
    std::vector<float> values;

    Field(int width, int height) : width(width), height(height), values((size_t)width * height) {}
    float &at(int x, int y) { return values[(size_t)y * width + x]; }
    float at(int x, int y) const { return values[(size_t)y * width + x]; }

    // Linear; places outside are moved to the edge.
    float between(float x, float y) const {
        x = std::min(std::max(x, 0.0f), width - 1.001f);
        y = std::min(std::max(y, 0.0f), height - 1.001f);
        const int ix = (int)x, iy = (int)y;
        const float *p = &values[(size_t)iy * width + ix];
        return mix(mix(p[0], p[1], x - ix), mix(p[width], p[width + 1], x - ix), y - iy);
    }
};

class FlameGas {
public:
    static const int FINER = 4;

    FlameGas(int width, int height);            // of the coarse grid
    void step(float seconds);

    const Field &gas() const { return gas_; }           // 1 = what comes out of the wood, 0 = burnt or air
    const Field &folds() const { return folds_; }       // a mark the gas was born with: equal along a sheet
    const Field &across() const { return u_; }          // coarse cells per second
    const Field &upward() const { return v_; }

private:
    void feed(float seconds);
    void lift_and_swirl(float seconds);
    void swell_and_solve();
    void push_apart();
    void look_back(float seconds);
    void carry_gas(float seconds);
    void carry_speed();
    float gas_in(int x, int y) const;                   // mean over a coarse cell

    Field u_, v_, pressure_, curl_, source_, next_u_, next_v_;
    Field way_x_, way_y_;                               // what is in a cell now came this far in the last step
    Field gas_, folds_, next_gas_, next_folds_;
    float time_ = 100;                                  // away from where the noise mirrors itself
};

}  // namespace daiparticles

#endif
