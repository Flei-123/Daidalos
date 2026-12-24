#include "captions.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {
namespace {

uint32_t packed(const float *rgb, float alpha) {
    const auto byte = [](float v) { return (uint32_t)std::lround(std::min(1.0f, std::max(0.0f, v)) * 255); };
    return byte(alpha) << 24 | byte(rgb[2]) << 16 | byte(rgb[1]) << 8 | byte(rgb[0]);    // 0xAABBGGRR
}

}  // namespace

Captions::~Captions() { release(); }

void Captions::release() {
    for (auto &entry : faces_) {
        Face &f = entry.second;
        if (f.ui) dai_ui_destroy(f.ui);
        if (f.atlas) dai_render_texture_destroy(renderer_, f.atlas);
        if (f.font) dai_font_free(f.font);
    }
    faces_.clear();
    renderer_ = nullptr;
}

Captions::Face *Captions::face(int pixels, std::string *error) {
    Face &f = faces_[pixels];
    if (f.ui) return &f;
    char why[256] = { 0 };
    f.font = dai_font_load_ui((float)pixels, why, sizeof(why));
    if (!f.font) {
        *error = std::string("no font for subtitles (set DAI_FONT): ") + why;
        return nullptr;
    }
    uint32_t w = 0, h = 0;
    const uint8_t *coverage = dai_font_atlas(f.font, &w, &h);
    std::vector<uint8_t> rgba((size_t)w * h * 4, 255);
    for (size_t i = 0; i < (size_t)w * h; ++i) rgba[i * 4 + 3] = coverage[i];
    f.atlas = dai_render_texture_create(renderer_, rgba.data(), w, h, 0);
    f.ui = dai_ui_create(f.font, f.atlas);
    return &f;
}

bool Captions::show(dai_renderer *renderer, const std::vector<TextLine> &lines, std::string *error) {
    if (renderer_ != renderer) release();
    renderer_ = renderer;
    const float width = (float)dai_render_width(renderer), height = (float)dai_render_height(renderer);
    std::vector<dai_ui_vertex> vertices;
    std::vector<uint32_t> counts;
    std::vector<dai_texture> textures;
    for (const TextLine &line : lines) {
        const int pixels = std::max(8, (int)std::lround(line.size * height));
        Face *f = face(pixels, error);
        if (!f) return false;
        const dai_ui_input none{};
        dai_ui_begin(f->ui, width, height, &none);
        const float x = (width - dai_ui_text_width(f->ui, line.text.c_str())) / 2;
        const float y = line.height * height - (float)pixels / 2;
        const float shadow = std::max(1.0f, (float)pixels / 18), black[3] = { 0, 0, 0 };
        dai_ui_text_scaled(f->ui, x + shadow, y + shadow, line.text.c_str(), packed(black, 0.7f * line.alpha), 1.0f);
        dai_ui_text_scaled(f->ui, x, y, line.text.c_str(), packed(line.color, line.alpha), 1.0f);
        dai_ui_end(f->ui);
        const dai_ui_draw *draws = nullptr;
        const uint32_t n = dai_ui_draws(f->ui, &draws);
        for (uint32_t i = 0; i < n; ++i) {
            if (!draws[i].vertices || !draws[i].count) continue;
            vertices.insert(vertices.end(), draws[i].vertices, draws[i].vertices + draws[i].count);
            counts.push_back(draws[i].count);
            textures.push_back(draws[i].texture);
        }
    }
    dai_render_ui(renderer, vertices.data(), (uint32_t)vertices.size(), counts.data(), textures.data(),
                  (uint32_t)counts.size());
    return true;
}

}  // namespace daifilm
