// A file that stands for a picture whose compressed form is in the texture cache: a web export
// ships these instead of the source pictures (src/agent/export/picture_swap.cpp).
#ifndef DAI_GPUTEX_REFERENCE_HPP
#define DAI_GPUTEX_REFERENCE_HPP

#include "texture_data.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace gputex {

std::vector<uint8_t> write_reference(const std::string &key);
bool is_reference(const uint8_t *file, size_t size);

// True for a file that already is block compressed: a KTX2, or a reference whose cache file is there.
bool is_prepared(const uint8_t *file, size_t size);
bool read_prepared(const uint8_t *file, size_t size, TextureData *out, std::string *err);

} // namespace gputex

#endif
