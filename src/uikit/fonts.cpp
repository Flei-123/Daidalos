#include "fonts.hpp"

#include <cmath>

namespace daiui {
namespace {

// A game that animates sizes must not fill the memory with atlases.
constexpr size_t MOST_FACES = 48;

}  // namespace

FontBook::~FontBook() {
    for (const Face &f : faces_)
        if (f.font) dai_font_free(f.font);
}

const Face &FontBook::face(const std::string &family, float size, float scale) {
    const auto key = std::make_tuple(family, (int)std::lround(size), (int)std::lround(scale * 100));
    const auto found = known_.find(key);
    if (found != known_.end()) return faces_[(size_t)found->second];
    if (faces_.size() >= MOST_FACES) return faces_[0];

    Face face;
    face.size = (float)std::lround(size);
    face.index = (int)faces_.size();
    char err[256] = { 0 };
    const std::string file = !family.empty() && host_.font_file ? host_.font_file(family) : std::string();
    if (!file.empty())
        face.font = dai_font_load_memory(file.data(), file.size(), face.size, scale, err, sizeof(err));
    if (!face.font) face.font = dai_font_load_ui_scaled(face.size, scale, err, sizeof(err));
    if (face.font && host_.texture) {
        uint32_t w = 0, h = 0;
        const uint8_t *rgba = dai_font_atlas_rgba(face.font, &w, &h);
        face.texture = host_.texture(rgba, w, h);
    }
    known_.emplace(key, face.index);
    faces_.push_back(face);
    return faces_.back();
}

float FontBook::width(const Face &face, const char *utf8, size_t length) {
    const std::string text(utf8, length);
    uint32_t offset = 0, before = 0;
    float total = 0;
    while (uint32_t code = dai_utf8_next(text.c_str(), &offset)) {
        const dai_glyph *g = face.font ? dai_font_glyph(face.font, code) : nullptr;
        if (face.font && before) total += dai_font_kerning(face.font, before, code);
        total += g ? g->advance : face.size * 0.6f;
        before = code;
    }
    return total;
}

}  // namespace daiui
