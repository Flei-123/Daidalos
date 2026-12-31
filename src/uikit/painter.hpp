// Shapes into triangles: rounded corners, gradients, soft edges and clipping, in pixels.
#ifndef DAI_UIKIT_PAINTER_HPP
#define DAI_UIKIT_PAINTER_HPP

#include "fonts.hpp"
#include "rich_text.hpp"
#include "style.hpp"

namespace daiui {

uint32_t with_alpha(uint32_t color, float alpha);
uint32_t mix(uint32_t a, uint32_t b, float t);

class Painter {
public:
    Painter(std::vector<Batch> &out, float scale) : out_(out), scale_(scale) {}
    // Every coordinate below is in layout units.
    void clip(const Rect &r) { clip_ = scaled(r); }
    void solid_from(const Face &face);      // the atlas the plain shapes come from
    void fill(const Rect &r, float radius, const Fill &fill, float opacity);
    void rect(const Rect &r, float radius, uint32_t color);
    void border(const Rect &r, float radius, float width, uint32_t color);
    void shadow(const Rect &r, float radius, float drop, float blur, uint32_t color);
    void line(float x0, float y0, float x1, float y1, float width, uint32_t color);
    void image(const Rect &r, float radius, uint32_t texture, uint32_t tint);
    void text(const Face &face, float x, float y, const std::string &words, const RichStyle *styles,
              uint32_t color, uint32_t shadow, bool bold);

private:
    struct Point { float x, y, u, v; uint32_t color; };
    Rect scaled(const Rect &r) const;
    std::vector<Point> outline(const Rect &pixels, float radius) const;
    bool unclipped(const Point *points, size_t count) const;
    const std::vector<Point> &clipped(const Point *points, size_t count);
    void polygon(uint32_t texture, const Point *points, size_t count);
    void ring(const std::vector<Point> &inner, const std::vector<Point> &outer);
    void quad(uint32_t texture, const Rect &pixels, const Rect &uv, uint32_t color);
    float glyphs(const Face &face, float x, float y, const char *utf8, size_t length, uint32_t color);

    std::vector<Batch> &out_;
    std::vector<Point> cut_, kept_;         // of clipped(), kept so a letter costs no allocation
    float scale_;
    Rect clip_{ -1e9f, -1e9f, 2e9f, 2e9f };
    uint32_t white_texture_ = 0;
    float white_u_ = 0, white_v_ = 0;
};

}  // namespace daiui

#endif
