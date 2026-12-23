// A picture file of any kind the engine reads: PNG, JPEG or KTX2, told apart by
// its first bytes and never by its name.
#ifndef DAI_GPUTEX_PICTURE_HPP
#define DAI_GPUTEX_PICTURE_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace gputex {

struct Picture {
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> rgba;
};

/* `err` can also speak when this succeeds: a damaged file that still gave a
 * picture says what is wrong with it. */
bool read_picture(const uint8_t *file, size_t size, Picture *out, std::string *err);

} // namespace gputex

#endif
