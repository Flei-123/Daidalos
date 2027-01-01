// What holds a structure of boxes up, and what lets go when pieces are gone.
// Pure: no world, no scene, deterministic (tests/test_destruction.cpp).
#ifndef DAI_GAME_DESTRUCTION_SUPPORT_HPP
#define DAI_GAME_DESTRUCTION_SUPPORT_HPP

#include "daidalos.h"

#include <cstdint>
#include <vector>

namespace daidestruct {

struct Piece {
    dai_vec3 center{};
    dai_quat turn{ 0, 0, 0, 1 };
    dai_vec3 half{ 0.5f, 0.5f, 0.5f };
};

struct Rules {
    float touch = 0.05f;    // metres two pieces may be apart and still hold each other
    float reserve = 2.5f;   // times its intact load a piece carries before it breaks
    float span = 2;         // sideways steps a piece may hang from its neighbours
};

struct Verdict {
    std::vector<uint32_t> crushed;   // carried more than they can
    std::vector<uint32_t> loose;     // nothing holds them, or they tip over
};

class Frame {
public:
    void build(std::vector<Piece> pieces, const Rules &rules);
    void remove(uint32_t piece) { alive_[piece] = false; }

    // One wave of failures. Call again after removing them: collapse is progressive.
    Verdict judge() const;

    // Connected clusters of `set`, none larger than `most`.
    std::vector<std::vector<uint32_t>> clusters(const std::vector<uint32_t> &set, size_t most) const;

    const Piece &piece(uint32_t i) const { return pieces_[i]; }
    bool alive(uint32_t i) const { return alive_[i]; }
    uint32_t size() const { return (uint32_t)pieces_.size(); }
    const std::vector<uint32_t> &neighbours(uint32_t i) const { return near_[i]; }

private:
    std::vector<float> steps_from_ground() const;
    std::vector<float> loads(const std::vector<float> &steps) const;
    bool below(uint32_t lower, uint32_t upper) const;
    float overlap(uint32_t a, uint32_t b) const;
    std::vector<uint32_t> tipping() const;
    void compact(std::vector<uint32_t> group, size_t most, std::vector<std::vector<uint32_t>> *out) const;

    std::vector<Piece> pieces_;
    std::vector<dai_vec3> reach_;    // half size of the world aligned box
    std::vector<std::vector<uint32_t>> near_;
    std::vector<bool> alive_, anchored_;
    std::vector<float> weight_, intact_;
    std::vector<int> level_;
    int levels_ = 0;
    Rules rules_;
};

}  // namespace daidestruct

#endif
