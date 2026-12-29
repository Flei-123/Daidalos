#include "guides.hpp"

#include "../moment.hpp"
#include "picture_stats.hpp"

#include "screen.hpp"
#include "subject.hpp"

#include <algorithm>

namespace daifilm {
namespace direction {
namespace {

const uint8_t THIRD[3] = { 255, 255, 255 }, BOX[3] = { 80, 255, 80 };

void paint(Picture &picture, int width, int height, int x, int y, const uint8_t *rgb) {
    if (x < 0 || y < 0 || x >= width || y >= height) return;
    std::copy(rgb, rgb + 3, &picture[((size_t)y * width + x) * 3]);
}

void line(Picture &picture, int width, int height, Area a, const uint8_t *rgb) {
    for (int y = a.top; y < a.bottom; ++y)
        for (int x = a.left; x < a.right; ++x) paint(picture, width, height, x, y, rgb);
}

}  // namespace

void draw_guides(Picture &picture, int width, int height, const Shot &shot, const Moment &moment) {
    for (int i = 1; i <= 2; ++i) {
        line(picture, width, height, { width * i / 3, 0, width * i / 3 + 1, height }, THIRD);
        line(picture, width, height, { 0, height * i / 3, width, height * i / 3 + 1 }, THIRD);
    }
    const std::string name = shot.frame ? shot.frame->subjects[0] : subject_of(shot);
    Subject s;
    std::string unused;
    Frame2d f;
    if (name.empty() || shot.footage || !find_subject(name, &s, &unused)) return;
    if (!outline(moment.view.camera, (float)width / height, s, &f)) return;
    const int left = (int)((f.left + 1) / 2 * width), right = (int)((f.right + 1) / 2 * width);
    const int top = (int)((1 - f.top) / 2 * height), bottom = (int)((1 - f.bottom) / 2 * height);
    line(picture, width, height, { left, top, right, top + 2 }, BOX);
    line(picture, width, height, { left, bottom - 2, right, bottom }, BOX);
    line(picture, width, height, { left, top, left + 2, bottom }, BOX);
    line(picture, width, height, { right - 2, top, right, bottom }, BOX);
}

}  // namespace direction
}  // namespace daifilm
