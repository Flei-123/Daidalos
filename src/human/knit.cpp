#include "knit.hpp"

#include "../dai_parallel.hpp"

#include <algorithm>
#include <cmath>

namespace daihuman {

namespace {

const double PI = 3.14159265358979323846;
const int WIDTH = 1024, HEIGHT = 1024;
const int RIBS = 64, STITCHES = 80;
const double SLOPE = 2.2;              /* how strongly light shows the relief */

/* 0 in the furrow between two ribs, 1 on top of a stitch. Stitches lie in a V. */
double relief(int x, int y) {
    const double rib = double(x) * RIBS / WIDTH, across = rib - std::floor(rib), beside = std::fabs(across - 0.5) * 2;
    const double row = double(y) * STITCHES / HEIGHT - 0.6 * beside, along = row - std::floor(row);
    const double round = std::sqrt(std::max(0.0, 1 - beside * beside));
    return round * (0.72 + 0.28 * std::sin(PI * along)) * (1 - 0.18 * std::exp(-beside * beside * 40));
}

uint8_t byte(double v) { return uint8_t(std::lround(255 * std::max(0.0, std::min(1.0, v)))); }

} // namespace

void knit(V3 colour, Bitmap *color, Bitmap *normal) {
    for (Bitmap *b : { color, normal }) {
        b->width = WIDTH;
        b->height = HEIGHT;
        b->rgba.assign(size_t(WIDTH) * HEIGHT * 4, 255);
    }
    daipar::for_rows(HEIGHT, [&](int y) {
        for (int x = 0; x < WIDTH; ++x) {
            const size_t at = (size_t(y) * WIDTH + size_t(x)) * 4;
            const double light = 0.5 + 0.6 * relief(x, y);
            const daimodel::V3 n = daimodel::normalise(daimodel::v3(SLOPE * (relief(x - 1, y) - relief(x + 1, y)), SLOPE * (relief(x, y + 1) - relief(x, y - 1)), 1));
            const double shown[3] = { colour.x * light, colour.y * light, colour.z * light }, bent[3] = { n.x, n.y, n.z };
            for (size_t c = 0; c < 3; ++c) {
                color->rgba[at + c] = byte(shown[c]);
                normal->rgba[at + c] = byte(0.5 + 0.5 * bent[c]);
            }
        }
    }, 16);
}

} // namespace daihuman
