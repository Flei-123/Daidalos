// The UI font. Text is rasterised at the size it is shown at, one atlas per
// size, so a label never is a 16 px raster stretched to 50.
#include "game_state.hpp"

#include <cmath>

namespace daigame {
namespace {

constexpr float BASE_SIZE = 16.0f;      // what gui sizes and widths are measured against
constexpr size_t MOST_SIZES = 24;       // a game with animated sizes stretches the base font after that

dai_texture atlas_texture(dai_renderer *r, dai_font *font) {
    uint32_t w = 0, h = 0;
    const uint8_t *rgba = dai_font_atlas_rgba(font, &w, &h);
    return dai_render_texture_create(r, rgba, w, h, 0);
}

int sized_font(void *, float scale, dai_font **font, dai_texture *texture) {
    State &g = state();
    const float display = dai_ui_scale_get(g.ui);
    const float size = BASE_SIZE * scale;
    const uint64_t key = (uint64_t)std::lround(size * 4) << 32 | (uint64_t)std::lround(display * 100);
    auto found = g.sized_fonts.find(key);
    if (found == g.sized_fonts.end()) {
        if (g.sized_fonts.size() >= MOST_SIZES) return 0;
        char err[256] = { 0 };
        dai_font *loaded = dai_font_load_ui_scaled(size, display, err, sizeof(err));
        if (!loaded) return 0;
        found = g.sized_fonts.emplace(key, SizedFont{ loaded, atlas_texture(g.renderer, loaded) }).first;
    }
    *font = found->second.font;
    *texture = found->second.texture;
    return 1;
}

}  // namespace

// A system font; one that fails to load costs the labels, not the game.
void open_ui_font(dai_renderer *r) {
    State &g = state();
    char err[256] = { 0 };
    g.font = dai_font_load_ui(BASE_SIZE, err, sizeof(err));
    if (!g.font) {
        log("no UI font (%s) - text components will not draw", err);
        return;
    }
    g.ui = dai_ui_create(g.font, atlas_texture(r, g.font));
    dai_ui_font_source_set(g.ui, sized_font, nullptr);
}

void close_ui_font() {
    State &g = state();
    if (g.ui) dai_ui_destroy(g.ui);
    for (const auto &sized : g.sized_fonts) dai_font_free(sized.second.font);
    g.sized_fonts.clear();
    if (g.font) dai_font_free(g.font);
    g.ui = nullptr;
    g.font = nullptr;
}

}  // namespace daigame
