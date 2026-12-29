// The head seen from its own middle: directions instead of places, so that caps and hair
// can be compared along one line.
#ifndef DAI_HUMAN_SKULL_HPP
#define DAI_HUMAN_SKULL_HPP

#include "sheet.hpp"

#include "../modelling/bvh.hpp"

namespace daihuman {

/* Around the head from the front over its left side, and up from its middle; radians. */
struct Bearing { double around = 0, up = 0; };

V3 direction(Bearing b);
Bearing bearing_of(V3 direction);

class Skull {
public:
    explicit Skull(const Body &body);

    V3 middle() const { return middle_; }
    double eyes() const { return eyes_; }              /* height */
    double crown() const { return crown_; }
    uint16_t top() const { return top_; }              /* the body's highest point */
    V3 at(Bearing b, double far) const { return daimodel::add(middle_, daimodel::mul(direction(b), far)); }

    /* Metres from the middle to the skin, 0 = none there. */
    double skin(V3 direction) const;
    double with_ears(V3 direction) const;

private:
    daimodel::TriMesh mesh_;
    daimodel::Bvh     surface_;
    V3                middle_;
    double            eyes_ = 0, crown_ = 0;
    uint16_t          top_ = 0;
};

} // namespace daihuman

#endif
