// Pictures of the film: averaged in linear light, faded and crossfaded.
#ifndef DAI_FILM_PIXELS_HPP
#define DAI_FILM_PIXELS_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

namespace daifilm {

typedef std::vector<uint8_t> Picture;   // RGB, row by row

const uint32_t FINE_STEPS = 256;       // steps between two bytes, before rounding

// A byte out of `fine` (in 1/FINE_STEPS of a byte) for the value at index `place`.
uint8_t to_byte(uint32_t fine, size_t place);

// Several RGBA pictures into one, averaged as light and not as sRGB numbers,
// so that a moving highlight stays bright.
class Average {
public:
    void start(size_t pixels);
    void add(const std::vector<uint8_t> &rgba);
    void finish(Picture *out) const;

private:
    std::vector<uint32_t> sum_;
    uint32_t count_ = 0;
};

// 0 = nothing but `colour` (r,g,b of 0..1), 1 = unchanged.
void fade(Picture *picture, float level, const float *colour);
// `weight` of `over` on top of `under`; both of one size.
void crossfade(const Picture &under, const Picture &over, float weight, Picture *out);

}  // namespace daifilm

#endif
