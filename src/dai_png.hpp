// PNG encoding in memory, for files that embed pictures (glTF).
#ifndef DAI_PNG_HPP
#define DAI_PNG_HPP

#include <cstdint>
#include <vector>

namespace daiimg {

/* 8 bit RGB from tightly packed RGBA rows; alpha is dropped. */
std::vector<uint8_t> encode_png_rgb(const uint8_t *rgba, uint32_t w, uint32_t h);

} // namespace daiimg

#endif
