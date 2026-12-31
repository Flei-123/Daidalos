// What the font loader and the outline readers share. Private to the font code.
#ifndef DAI_FONT_DATA_HPP
#define DAI_FONT_DATA_HPP

#include "cff.hpp"
#include "dai_font.h"
#include "outline.hpp"
#include "reader.hpp"

#include <unordered_map>
#include <vector>

struct dai_font {
    std::vector<uint8_t> data;
    daifont::Reader r;
    size_t glyf = 0, loca = 0, cmap = 0, hmtx = 0;
    uint32_t glyf_len = 0;
    int loca_long = 0;
    uint16_t num_glyphs = 0, num_hmetrics = 0;
    float units_per_em = 1000.0f;
    float scale = 1.0f;
    float ascent = 0, descent = 0, line_gap = 0;

    std::vector<uint8_t> atlas;
    std::vector<uint8_t> atlas_rgba;
    uint32_t aw = 0, ah = 0;
    float white_u = 0.0f, white_v = 0.0f;   // centre of the reserved solid block
    std::unordered_map<uint32_t, dai_glyph> glyphs;

    daifont::CffTable cff;          // OpenType fonts with cubic outlines
    size_t gpos = 0, kern = 0;
    mutable std::unordered_map<uint64_t, float> pairs;  // kerning by both characters, as it was asked for
};

namespace daifont {

// One glyph's contours in font units, whichever way the font stores them.
void contours_of(const dai_font *f, uint32_t gid, std::vector<Contour> &out);
bool glyf_contours(const dai_font *f, uint32_t gid, std::vector<Contour> &out);
uint32_t glyph_index(const dai_font *f, uint32_t codepoint);
// In font units, 0 without a pair.
int pair_adjustment(const dai_font *f, uint32_t left_gid, uint32_t right_gid);
uint32_t advance_of(const dai_font *f, uint32_t gid);
// How far an H stands above the line.
double capital_height(const dai_font *f);

}  // namespace daifont

#endif
