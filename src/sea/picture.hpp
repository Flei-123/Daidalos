// A moment of the sea as the renderer takes it (include/dai_sea.h): places, slopes and
// where foam lies.
#ifndef DAI_SEA_PICTURE_HPP
#define DAI_SEA_PICTURE_HPP

#include "field.hpp"

#include <memory>
#include <vector>

namespace daisea {

class Picture {
public:
    // The surface `share` of the way from one second to another. Foam is what was
    // squeezed during the last seconds, so it depends on the moment only and not on
    // which pictures were drawn before.
    void draw(Field *field, double from, double to, float share);
    const float *moved() const { return moved_.data(); }
    const float *slopes() const { return slopes_.data(); }

private:
    static const int REMEMBERED = 14;
    struct Squeeze { alignas(32) float of[TILES][CELLS]; };

    void remember(Field *field, double seconds);
    // How much each remembered step still counts at a moment, the latest first.
    void weigh_foam(double seconds, float weight[REMEMBERED]) const;
    void foam_of(int tile, const float weight[REMEMBERED], float *foam) const;

    std::vector<float> moved_, slopes_;
    std::unique_ptr<Squeeze[]> past_;       // [step % REMEMBERED]
    long step_ = -1;                        // the latest one in past_
    uint32_t revision_ = 0;
};

}  // namespace daisea

#endif
