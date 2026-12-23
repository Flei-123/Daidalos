// DEFLATE encoder (RFC 1951) in a zlib wrapper (RFC 1950). The reader is
// src/dai_inflate.cpp.
#ifndef DAI_DEFLATE_HPP
#define DAI_DEFLATE_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

namespace daiimg {

/* Blocks of the input are compressed on every core. The bytes depend on the
 * input alone, never on the number of cores. */
std::vector<uint8_t> zlib_compress(const uint8_t *data, size_t size);

} // namespace daiimg

#endif
