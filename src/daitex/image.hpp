// A square float image, grey or colour, and the ways to read it.
#ifndef DAI_DAITEX_IMAGE_HPP
#define DAI_DAITEX_IMAGE_HPP

#include "math.hpp"

#include <cstddef>
#include <vector>

namespace daitex {

struct Image {
    uint32_t size = 0;
    int      channels = 1;             /* 1 or 3 */
    std::vector<float> px;             /* row major, row 0 = v 0 */

    void reset(uint32_t edge, int channel_count) {
        size = edge;
        channels = channel_count;
        px.assign((size_t)edge * edge * channel_count, 0.0f);
    }
    void release() { std::vector<float>().swap(px); size = 0; }
    float *row(int y) { return &px[(size_t)y * size * channels]; }
};

/* An image as one node sees it: all of it, one channel of it, or nothing. A
 * grey image reads the same in every channel. */
struct View {
    const float *px = nullptr;
    uint32_t     size = 0;
    int          stride = 0;
    int          spread = 0;           /* 1 when c picks a channel */

    View() = default;
    View(const Image &im, int channel)
        : px(im.px.data() + (im.channels == 3 && channel > 0 ? channel : 0)),
          size(im.size), stride(im.channels),
          spread(im.channels == 3 && channel < 0 ? 1 : 0) {}

    bool  connected() const { return px != nullptr; }
    bool  colour() const { return spread == 1; }
    float at(size_t pixel, int c = 0) const {
        return px ? px[pixel * stride + (size_t)(c * spread)] : 0.0f;
    }
    /* Wrapped: a tile's neighbour is the tile itself. */
    float wrapped(int x, int y, int c = 0) const {
        const int n = (int)size;
        return at((size_t)wrapi(y, n) * size + wrapi(x, n), c);
    }
    /* Bilinear, wrapped, in texels; 0.5 is the centre of the first one. */
    float bilinear(float x, float y, int c = 0) const {
        if (!px) return 0.0f;
        x -= 0.5f; y -= 0.5f;
        const float fx = std::floor(x), fy = std::floor(y);
        const int ix = (int)fx, iy = (int)fy;
        const float tx = x - fx, ty = y - fy;
        return lerpf(lerpf(wrapped(ix, iy, c), wrapped(ix + 1, iy, c), tx),
                     lerpf(wrapped(ix, iy + 1, c), wrapped(ix + 1, iy + 1, c), tx), ty);
    }
};

} // namespace daitex

#endif
