#include "maps.hpp"

#include "dai_parallel.hpp"
#include "dai_png.hpp"
#include "font/font_data.hpp"
#include "gputex/picture.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace daitex {

namespace {

/* Raise it whenever the same graph bakes to other pixels than before, and every
 * project bakes its textures anew. tests/test_daitex_surfaces.cpp notices. */
const uint32_t BAKER_VERSION = 2;

const char *const STAMP_KEY = "daitex";

class Fnv {
public:
    void add(const void *data, size_t size) {
        const uint8_t *bytes = (const uint8_t *)data;
        for (size_t i = 0; i < size; ++i) value_ = (value_ ^ bytes[i]) * 1099511628211ull;
    }
    uint64_t value() const { return value_; }

private:
    uint64_t value_ = 1469598103934665603ull;
};

std::string hex(uint64_t v) {
    char text[17];
    std::snprintf(text, sizeof(text), "%016llx", (unsigned long long)v);
    return text;
}

/* Everything that decides the pixels. The resolution is on its own because a
 * caller may ask for another one than the file names. */
uint64_t recipe_of(const Graph &g) {
    Fnv hash;
    const std::string head = std::to_string(BAKER_VERSION) + "/" + std::to_string(g.resolution) + "/";
    hash.add(head.data(), head.size());
    hash.add(g.text.data(), g.text.size());
    for (const Node &n : g.nodes) {
        if (n.font) hash.add(n.font->data.data(), n.font->data.size());
        if (!n.picture) continue;
        hash.add(&n.picture->w, sizeof(n.picture->w));
        hash.add(n.picture->rgba.data(), n.picture->rgba.size());
    }
    return hash.value();
}

/* "recipe digest", or nothing when one of the files is missing or differs. */
bool stamped_digest(const std::vector<std::string> &paths, uint64_t recipe, uint64_t *digest) {
    const std::string first = daiimg::read_png_text(paths[0].c_str(), STAMP_KEY);
    if (first.compare(0, 17, hex(recipe) + " ") != 0) return false;
    for (const std::string &path : paths)
        if (daiimg::read_png_text(path.c_str(), STAMP_KEY) != first) return false;
    *digest = std::strtoull(first.c_str() + 17, nullptr, 16);
    return true;
}

bool is_surface(const Graph &g) { return !g.detail; }
bool glows(const Graph &g) { return !g.detail && g.glows(); }
bool is_detail(const Graph &g) { return g.detail; }

} // namespace

const std::vector<MapFile> &map_files() {
    static const std::vector<MapFile> files = {
        { "_basecolor.png", &Bake::base_color, is_surface },
        { "_orm.png", &Bake::orm, is_surface },
        { "_normal.png", &Bake::normal, is_surface },
        { "_emissive.png", &Bake::emissive, glows },
        { "_detail.png", &Bake::detail, is_detail },
    };
    return files;
}

std::string map_path(const std::string &daitex_path, const char *suffix) {
    const size_t dot = daitex_path.find_last_of('.'), slash = daitex_path.find_last_of("/\\");
    const bool has_extension = dot != std::string::npos && (slash == std::string::npos || dot > slash);
    return (has_extension ? daitex_path.substr(0, dot) : daitex_path) + suffix;
}

std::vector<std::string> map_paths(const Graph &g, const std::string &daitex_path) {
    std::vector<std::string> paths;
    for (const MapFile &m : map_files()) if (m.wanted(g)) paths.push_back(map_path(daitex_path, m.suffix));
    return paths;
}

bool update_maps(const Graph &g, const std::string &daitex_path, MapsResult *result, std::string *err) {
    const uint64_t recipe = recipe_of(g);
    result->size = g.resolution;
    result->baked = !stamped_digest(map_paths(g, daitex_path), recipe, &result->digest);
    if (!result->baked) return true;

    Bake b;
    if (!bake(g, &b)) { if (err) *err = "nothing to bake"; return false; }
    result->digest = digest(b);
    const daiimg::PngText stamp = { STAMP_KEY, hex(recipe) + " " + hex(result->digest) };
    for (const MapFile &m : map_files()) {
        if (!m.wanted(g)) continue;
        const std::string path = map_path(daitex_path, m.suffix);
        const bool cut = m.pixels == &Bake::base_color && !g.covers_all();
        const auto write = cut ? daiimg::write_png_rgba : daiimg::write_png_rgb;
        if (write(path.c_str(), (b.*(m.pixels)).data(), b.size, b.size, &stamp)) continue;
        if (err) *err = "cannot write " + path;
        return false;
    }
    return true;
}

/* A number per row, then one over the rows: rows can be read on every core. */
uint64_t digest(const Bake &b) {
    Fnv all;
    for (const MapFile &m : map_files()) {
        const std::vector<uint8_t> &pixels = b.*(m.pixels);
        if (pixels.empty()) continue;
        std::vector<uint64_t> rows(b.size);
        daipar::for_rows((int)b.size, [&](int y) {
            Fnv row;
            row.add(&pixels[(size_t)y * b.size * 4], (size_t)b.size * 4);
            rows[(size_t)y] = row.value();
        });
        all.add(m.suffix, std::char_traits<char>::length(m.suffix));
        all.add(rows.data(), rows.size() * sizeof(rows[0]));
    }
    return all.value();
}

bool preview(const Graph &g, const std::string &daitex_path, uint32_t size, std::vector<uint8_t> *out) {
    std::vector<uint8_t> pixels;
    uint32_t w = 0, h = 0;
    if (!daiimg::read_png_file(map_paths(g, daitex_path)[0].c_str(), pixels, &w, &h, nullptr, 0)) return false;
    out->resize((size_t)size * size * 4);
    for (uint32_t y = 0; y < size; ++y)
        for (uint32_t x = 0; x < size; ++x)
            std::copy_n(&pixels[((size_t)(y * h / size) * w + x * w / size) * 4], 4, &(*out)[((size_t)y * size + x) * 4]);
    return true;
}

} // namespace daitex
