// A piece of coverage and what a title does with it: blur it and lay it over a picture.
#ifndef DAI_FILM_TITLE_MASK_HPP
#define DAI_FILM_TITLE_MASK_HPP

#include "pixels.hpp"

#include <cstddef>
#include <vector>

namespace daifilm {

struct Mask {
    int left = 0, top = 0, width = 0, height = 0;    // place in the picture
    std::vector<float> cover;                        // 0..1, row by row

    void reset(int left, int top, int width, int height);
};

// Adds coverage from 8 bit pixels at (x, y) of the picture; y may lie between two pixels.
void stamp(Mask &mask, const uint8_t *source, size_t stride, int width, int height, int x, float y);
// Close to a Gaussian blur of this sigma in pixels; 0 leaves the mask.
void blur(Mask &mask, float sigma);
// Paints the colour (0..1) through the mask onto an RGB picture of width x height.
void paint(Picture *picture, int width, int height, const Mask &mask, const float *rgb, float opacity, int dy = 0);

}  // namespace daifilm

#endif
