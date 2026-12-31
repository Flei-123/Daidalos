// Compressed textures on disk, named by what they were made from. Compressing
// takes a moment, so it is done once per picture and machine.
#ifndef DAI_GPUTEX_CACHE_HPP
#define DAI_GPUTEX_CACHE_HPP

#include "texture_data.hpp"

#include <cstdint>
#include <string>

namespace gputex {

/* DAI_TEXTURE_CACHE names the folder, or is "off". Otherwise the user's cache
 * folder; empty when there is none. */
std::string cache_dir();

/* Removes what was unused longest until the folder is down to `target` bytes, if it holds more
 * than `limit`. Never what was used in the last week. cache_store does this once per run. */
void cache_trim(const std::string &dir, uint64_t limit, uint64_t target);

/* The purposes whose result is block compressed and therefore kept (the surface maps). */
inline constexpr const char *COMPRESSED_PURPOSES[] = { "colour", "data", "normal", "foliage" };

/* Identifies a result: the source bytes, what they are for, how it is made. */
std::string cache_key(const uint8_t *source, size_t size, const std::string &purpose);

bool cache_has(const std::string &key);
bool cache_load(const std::string &key, TextureData *out);
/* Failing to store is no error: the texture is made again next time. */
void cache_store(const std::string &key, const TextureData &texture);

} // namespace gputex

#endif
