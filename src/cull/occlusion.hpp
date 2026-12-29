// What is behind walls and hills: a small depth picture drawn on the CPU from
// boxes and the ground, and the question whether something is wholly behind it.
// No frame of delay, so nothing pops in. No Vulkan here.
#ifndef DAI_CULL_OCCLUSION_HPP
#define DAI_CULL_OCCLUSION_HPP

#include "daidalos.h"

#include <cstdint>
#include <vector>

namespace daicull {

// A box in a frame turned by `turn`: world = turn * local.
struct Box {
    dai_quat turn{ 0, 0, 0, 1 };
    dai_vec3 lo{}, hi{};
};

Box box_of(dai_vec3 position, dai_quat turn, dai_vec3 middle, dai_vec3 half);

class Occlusion {
public:
    // `viewproj` column major, w = distance along the view. Clears the picture.
    void begin(const float viewproj[16], dai_vec3 eye, float near_plane, uint32_t width, uint32_t height);
    // A solid, opaque box. Marks only pixels it covers completely, at the
    // farthest depth it has in them.
    void add_box(const Box &box);
    // One triangle of a closed surface that lies below what is drawn (the
    // ground, lowered): sampled at pixel centres, so neighbours leave no seam.
    void add_under_surface(dai_vec3 a, dai_vec3 b, dai_vec3 c);
    // True only if every pixel the box can touch has something nearer.
    bool hides(const Box &box) const;

    uint32_t width() const { return width_; }

private:
    struct Point { float x, y, w; };            // clip space
    struct Screen { float x, y; };              // pixels
    struct Depth { float a, b, c; };            // 1/w at a pixel position

    Point clip(dai_vec3 world) const;
    Screen screen(const Point &p) const;
    bool depth_plane(const Point &p, const Point &q, const Point &r, Depth *out) const;
    void fill(const std::vector<Screen> &convex, const Depth *planes, int count, float shrink);

    float m_[16] = {};
    dai_vec3 eye_{};
    float near_ = 0.1f;
    uint32_t width_ = 0, height_ = 0;
    std::vector<float> nearest_;                // per pixel the largest 1/w drawn, 0 = nothing
};

}  // namespace daicull
#endif
