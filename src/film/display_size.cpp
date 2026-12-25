#include "screens.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {

void display_size(uint32_t width, uint32_t height, double aspect, uint32_t *out_width, uint32_t *out_height) {
    *out_width = width;
    *out_height = height;
    // within a percent a border would be a flickering line, not a border
    if (aspect <= 0 || std::fabs(aspect * height / width - 1.0) < 0.01) return;
    if (aspect * height > width) *out_width = (uint32_t)std::lround(height * aspect);
    else *out_height = (uint32_t)std::lround(width / aspect);
}

}  // namespace daifilm
