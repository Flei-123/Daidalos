// Fire running over a grid of ground cells. Pure and deterministic
// (tests/test_wildfire.cpp).
#ifndef DAI_GAME_WILDFIRE_SPREAD_HPP
#define DAI_GAME_WILDFIRE_SPREAD_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

namespace daifire {

enum class Cell : uint8_t { fresh, burning, burnt };

struct Rules {
    float speed = 2;          // m/s without wind
    float burns = 20;         // seconds a cell stays alight
    float wind_x = 0, wind_z = 0;   // m/s
    uint32_t seed = 1;
};

class Grid {
public:
    void make(int cells_x, int cells_z, float cell, const Rules &rules);
    bool ignite(int x, int z);
    void step(float seconds);

    Cell at(int x, int z) const { return state_[index(x, z)]; }
    int width() const { return width_; }
    int depth() const { return depth_; }
    float cell() const { return cell_; }
    uint32_t burning() const { return burning_; }
    uint32_t burnt() const { return burnt_; }

private:
    size_t index(int x, int z) const { return (size_t)z * width_ + x; }
    void heat_neighbours(int x, int z, float seconds);

    int width_ = 0, depth_ = 0;
    float cell_ = 1;
    Rules rules_;
    std::vector<Cell> state_;
    std::vector<float> heat_, needs_, left_;
    uint32_t burning_ = 0, burnt_ = 0;
};

}  // namespace daifire

#endif
