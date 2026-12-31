// What a window shows while there is no scene to draw yet: a thin bar on black.
#include "game_state.hpp"

#include "dai_ui.h"

#include <algorithm>

namespace daigame {
namespace {

const float BAR_WIDTH = 0.26f, BAR_AT = 0.86f;                  // of the picture's width and height
const float BAR_HEIGHT = 3;                                     // pixels at 720 lines
const uint32_t BLACK = 0xFF040303, TROUGH = 0xFF2A2624, FILL = 0xFFB4BEC4;     // 0xAABBGGRR

void add_box(std::vector<dai_ui_vertex> *out, float x, float y, float w, float h, uint32_t color) {
    const dai_ui_vertex corner[] = { { x, y, 0, 0, color }, { x + w, y, 0, 0, color }, { x + w, y + h, 0, 0, color }, { x, y + h, 0, 0, color } };
    for (int i : { 0, 1, 2, 0, 2, 3 }) out->push_back(corner[i]);
}

}  // namespace

bool render_loading(float share) {
    dai_renderer *const r = state().renderer;
    if (!r) return false;
    const float w = (float)dai_render_width(r), h = (float)dai_render_height(r);
    const float x = w * (1 - BAR_WIDTH) / 2, y = h * BAR_AT, thick = BAR_HEIGHT * h / 720;
    std::vector<dai_ui_vertex> boxes;
    add_box(&boxes, 0, 0, w, h, BLACK);
    add_box(&boxes, x, y, w * BAR_WIDTH, thick, TROUGH);
    add_box(&boxes, x, y, w * BAR_WIDTH * std::min(std::max(share, 0.0f), 1.0f), thick, FILL);
    const uint32_t count = (uint32_t)boxes.size(), white = 0;
    dai_render_ui(r, boxes.data(), count, &count, &white, 1);
    dai_render_postfx(r, nullptr);      // the eyes of the last scene may be shut
    return dai_render_frame(r, nullptr, 0) == DAI_OK;
}

}  // namespace daigame
