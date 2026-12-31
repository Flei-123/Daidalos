#include "reference.hpp"

#include "cache.hpp"
#include "ktx2.hpp"

#include <cstring>

namespace gputex {

namespace {

const char MAGIC[] = "DAIREF1\n";
const size_t MAGIC_SIZE = sizeof(MAGIC) - 1;

} // namespace

std::vector<uint8_t> write_reference(const std::string &key) {
    std::vector<uint8_t> out(MAGIC, MAGIC + MAGIC_SIZE);
    out.insert(out.end(), key.begin(), key.end());
    return out;
}

bool is_reference(const uint8_t *file, size_t size) {
    return size > MAGIC_SIZE && !std::memcmp(file, MAGIC, MAGIC_SIZE);
}

bool is_prepared(const uint8_t *file, size_t size) { return is_reference(file, size) || is_ktx2(file, size); }

bool read_prepared(const uint8_t *file, size_t size, TextureData *out, std::string *err) {
    if (!is_reference(file, size)) return read_ktx2(file, size, out, err);
    const std::string key(reinterpret_cast<const char *>(file) + MAGIC_SIZE, size - MAGIC_SIZE);
    if (cache_load(key, out)) return true;
    if (err) *err = "compressed texture " + key + " is missing";
    return false;
}

} // namespace gputex
