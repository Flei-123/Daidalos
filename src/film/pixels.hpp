// Pictures of the film: averaged in linear light, faded and crossfaded.
#ifndef DAI_FILM_PIXELS_HPP
#define DAI_FILM_PIXELS_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

namespace daifilm {

typedef std::vector<uint8_t> Picture;   // RGB, row by row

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

// 0 = black, 1 = unchanged.
void fade(Picture *picture, float level);
// `weight` of `over` on top of `under`; both of one size.
void crossfade(const Picture &under, const Picture &over, float weight, Picture *out);

}  // namespace daifilm

#endif
