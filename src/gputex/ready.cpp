#include "ready.hpp"

#include <map>
#include <mutex>

namespace gputex {

namespace {

const size_t MOST_WAITING = 1u << 30;

struct Shelf {
    std::mutex mutex;
    std::map<std::string, TextureData> textures;
    size_t bytes = 0;
};

Shelf &shelf() {
    static Shelf s;
    return s;
}

} // namespace

bool ready_put(const std::string &key, TextureData &&texture) {
    Shelf &s = shelf();
    const std::lock_guard<std::mutex> lock(s.mutex);
    const size_t size = texture.bytes.size();
    if (s.bytes + size > MOST_WAITING) return false;
    if (s.textures.emplace(key, std::move(texture)).second) s.bytes += size;
    return true;
}

bool ready_take(const std::string &key, TextureData *out) {
    Shelf &s = shelf();
    const std::lock_guard<std::mutex> lock(s.mutex);
    const auto found = s.textures.find(key);
    if (found == s.textures.end()) return false;
    *out = std::move(found->second);
    s.bytes -= out->bytes.size();
    s.textures.erase(found);
    return true;
}

void ready_clear() {
    Shelf &s = shelf();
    const std::lock_guard<std::mutex> lock(s.mutex);
    s.textures.clear();
    s.bytes = 0;
}

} // namespace gputex
