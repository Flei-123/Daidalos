#include "paint.hpp"

#include "curve.hpp"
#include "mask.hpp"
#include "motion.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {
namespace {

const float SHADOW_SPREAD = 1.25f;      // blurred thin strokes are faint; this brings the halo back
const float SHADOW_FALL = 0.015f;       // font sizes below the letters
const float BAND_REACH = 2.5f, BAND_OVERLAP = 0.25f;    // font sizes around the text's edge
const float BLACK[3] = { 0, 0, 0 };

struct Word {
    Mask text, shadow;
    float opacity = 0;
};

// The glyph's coverage in the font atlas, stamped where the letter stands.
void stamp_letter(Mask &mask, const dai_font *font, const Letter &letter, float drop) {
    const dai_glyph *g = dai_font_glyph(font, letter.codepoint);
    if (!g) return;
    uint32_t atlas_width = 0, atlas_height = 0;
    const uint8_t *atlas = dai_font_atlas(font, &atlas_width, &atlas_height);
    const size_t left = (size_t)std::lround(g->u0 * atlas_width), top = (size_t)std::lround(g->v0 * atlas_height);
    const int width = (int)std::lround(g->x1 - g->x0), height = (int)std::lround(g->y1 - g->y0);
    stamp(mask, atlas + top * atlas_width + left, atlas_width, width, height,
          (int)std::lround(letter.x + g->x0), letter.baseline + g->y0 + drop);
}

Word set_word(const Layout &layout, const std::vector<Letter> &letters, const TitleStyle &style,
              const WordMotion &motion) {
    Word word;
    word.opacity = motion.opacity;
    const float size = layout.size, soft = style.soft * size, drop = motion.drop * size;
    const int room = (int)std::ceil(3 * (motion.blur * size + soft)) + 2;
    // a glyph never leaves its em square by more than this
    const int left = (int)std::floor(letters.front().x - size / 2) - room;
    const int right = (int)std::ceil(letters.back().x + size * 1.5f) + room;
    const int top = (int)std::floor(letters.front().baseline - size * 1.3f + drop) - room;
    const int bottom = (int)std::ceil(letters.front().baseline + size * 0.5f + drop) + room;
    word.text.reset(left, top, right - left, bottom - top);
    for (const Letter &letter : letters) stamp_letter(word.text, layout.font, letter, drop);
    blur(word.text, motion.blur * size);
    if (style.shadow <= 0) return word;
    word.shadow = word.text;
    blur(word.shadow, soft);
    for (float &cover : word.shadow.cover) cover = std::min(1.0f, cover * SHADOW_SPREAD);
    return word;
}

// A band that darkens from beyond the text to the nearer edge of the picture.
void paint_ground(const Box &text, float size, float strength, int width, int height, Picture *picture) {
    if (strength <= 0 || text.empty()) return;
    const bool low = text.top + text.bottom >= (float)height;
    const float full = low ? text.top + BAND_OVERLAP * size : text.bottom - BAND_OVERLAP * size;
    const float clear = low ? text.top - BAND_REACH * size : text.bottom + BAND_REACH * size;
    const int from = std::max(0, low ? (int)clear : 0), to = std::min(height, low ? height : (int)std::ceil(clear));
    Mask band;
    band.reset(0, from, width, to - from);
    for (int y = 0; y < band.height; ++y) {
        const float t = std::min(1.0f, std::max(0.0f, (from + y - clear) / (full - clear)));
        std::fill_n(&band.cover[(size_t)y * width], width, t * t * (3 - 2 * t));
    }
    paint(picture, width, height, band, BLACK, strength);
}

void colour_at(const Track &track, double local, float out[3]) {
    std::vector<float> v;
    const bool keyed = !track.keys.empty() && sample_track(track, local, NodePlace(), &v) && v.size() == 3;
    for (int i = 0; i < 3; ++i) out[i] = keyed ? std::min(1.0f, std::max(0.0f, v[i])) : 1.0f;
}

}  // namespace

bool Titles::draw_one(const Title &title, double local, int width, int height, Picture *picture,
                      std::string *error) {
    Layout layout;
    if (!lay_out(title, local, width, height, fonts_, &layout, error)) return false;
    const TitleStyle &style = title.style;
    const float opacity = std::min(1.0f, std::max(0.0f, title_value(style.opacity, local, 1)));
    std::vector<Word> words;
    for (size_t i = 0; i < layout.words.size(); ++i) {
        WordMotion motion = word_motion(title, (int)i, local);
        motion.opacity *= opacity;
        if (motion.opacity > 0) words.push_back(set_word(layout, layout.words[i], style, motion));
    }
    paint_ground(layout.block, layout.size, style.ground * opacity * ground_level(title, local), width, height,
                 picture);
    // every shadow below every letter, so one word's shadow never dims its neighbour
    const int fall = (int)std::lround(SHADOW_FALL * layout.size);
    for (const Word &w : words)
        paint(picture, width, height, w.shadow, BLACK, style.shadow * w.opacity, fall);
    float colour[3];
    colour_at(style.color, local, colour);
    for (const Word &w : words) paint(picture, width, height, w.text, colour, w.opacity);
    return true;
}

bool Titles::draw(double time, int width, int height, Picture *picture, std::string *error) {
    for (const Title &title : titles_) {
        if (time < title.start - 1e-6 || time >= title.end - 1e-6) continue;
        if (!draw_one(title, time - title.start, width, height, picture, error)) return false;
    }
    return true;
}

bool Titles::open_all(std::string *error) {
    Layout layout;
    for (const Title &title : titles_)
        if (!lay_out(title, 0, 1280, 720, fonts_, &layout, error)) {
            *error = "line " + std::to_string(title.line) + ": " + *error;
            return false;
        }
    return true;
}

}  // namespace daifilm
