// Glyph outlines as polygons, and how they become coverage.
#ifndef DAI_FONT_OUTLINE_HPP
#define DAI_FONT_OUTLINE_HPP

#include <cstdint>
#include <vector>

namespace daifont {

struct Point { float x, y; bool on_curve; };

struct Contour { std::vector<Point> pts; };

// Append the curve from `a` to `b` as line segments (without `a`).
void flatten_quad(std::vector<Point> &out, Point a, Point control, Point b);
void flatten_cubic(std::vector<Point> &out, Point a, Point control_a, Point control_b, Point b);

// Coverage of the contours in a w x h picture whose lower left corner is (ox, oy).
void rasterise(const std::vector<Contour> &contours, int w, int h, float ox, float oy, std::vector<uint8_t> &out);

}  // namespace daifont

#endif
