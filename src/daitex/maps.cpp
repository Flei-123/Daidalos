#include "maps.hpp"

namespace daiimg {
bool write_png_rgb(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h);
}

namespace daitex {

const std::vector<MapFile> &map_files() {
    static const std::vector<MapFile> files = {
        { "_basecolor.png", &Bake::base_color },
        { "_orm.png", &Bake::orm },
        { "_normal.png", &Bake::normal },
        { "_emissive.png", &Bake::emissive },
    };
    return files;
}

std::string map_path(const std::string &daitex_path, const char *suffix) {
    const size_t dot = daitex_path.find_last_of('.'), slash = daitex_path.find_last_of("/\\");
    const bool has_extension = dot != std::string::npos && (slash == std::string::npos || dot > slash);
    return (has_extension ? daitex_path.substr(0, dot) : daitex_path) + suffix;
}

bool write_maps(const Bake &b, const std::string &daitex_path, std::string *err) {
    if (!b.size) { if (err) *err = "nothing baked"; return false; }
    for (const MapFile &m : map_files()) {
        const std::vector<uint8_t> &pixels = b.*(m.pixels);
        if (pixels.empty()) continue;
        const std::string path = map_path(daitex_path, m.suffix);
        if (daiimg::write_png_rgb(path.c_str(), pixels.data(), b.size, b.size)) continue;
        if (err) *err = "cannot write " + path;
        return false;
    }
    return true;
}

uint64_t digest(const Bake &b) {
    uint64_t h = 1469598103934665603ull;               /* FNV-1a */
    for (const MapFile &m : map_files())
        for (uint8_t v : b.*(m.pixels)) { h ^= v; h *= 1099511628211ull; }
    return h;
}

void preview(const Bake &b, uint32_t size, std::vector<uint8_t> *out) {
    out->assign((size_t)size * size * 4, 255);
    if (!b.size) return;
    for (uint32_t y = 0; y < size; ++y)
        for (uint32_t x = 0; x < size; ++x) {
            const uint8_t *from = &b.base_color[((size_t)(y * b.size / size) * b.size + x * b.size / size) * 4];
            uint8_t *to = &(*out)[((size_t)y * size + x) * 4];
            for (int c = 0; c < 3; ++c) to[c] = from[c];
        }
}

} // namespace daitex
