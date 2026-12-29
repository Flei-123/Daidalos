// Rasterising occluders and testing boxes against them.
#include "occlusion.hpp"
#include "quat.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace daicull {
namespace {

const float SHRINK = 0.75f;         // of a pixel's half extent plus slack for the anti-aliasing jitter
const float NEARER_BY = 1.0001f;    // equal depth is not hidden: a box must not hide itself
const float BESIDE_EYE = 3.0f;      // near planes: closer boxes may be cut open by it

dai_vec3 corner(const Box &b, int i) {
    return rotated(b.turn, { i & 1 ? b.hi.x : b.lo.x, i & 2 ? b.hi.y : b.lo.y, i & 4 ? b.hi.z : b.lo.z });
}

}  // namespace

Box box_of(dai_vec3 position, dai_quat turn, dai_vec3 middle, dai_vec3 half) {
    const dai_vec3 p = rotated(inverse(turn), position);
    return { turn, { p.x + middle.x - half.x, p.y + middle.y - half.y, p.z + middle.z - half.z },
             { p.x + middle.x + half.x, p.y + middle.y + half.y, p.z + middle.z + half.z } };
}

void Occlusion::begin(const float viewproj[16], dai_vec3 eye, float near_plane, uint32_t width, uint32_t height) {
    std::memcpy(m_, viewproj, sizeof(m_));
    eye_ = eye;
    near_ = near_plane;
    width_ = width;
    height_ = height;
    nearest_.assign((size_t)width * height, 0.0f);
}

Occlusion::Point Occlusion::clip(dai_vec3 v) const {
    return { m_[0] * v.x + m_[4] * v.y + m_[8] * v.z + m_[12], m_[1] * v.x + m_[5] * v.y + m_[9] * v.z + m_[13],
             m_[3] * v.x + m_[7] * v.y + m_[11] * v.z + m_[15] };
}

Occlusion::Screen Occlusion::screen(const Point &p) const {
    return { (p.x / p.w * 0.5f + 0.5f) * (float)width_, (p.y / p.w * 0.5f + 0.5f) * (float)height_ };
}

// 1/w is linear over a flat face on the screen. Solved in clip space, so points
// behind the eye are as good as any other.
bool Occlusion::depth_plane(const Point &p, const Point &q, const Point &r, Depth *out) const {
    const float det = p.x * (q.y * r.w - q.w * r.y) - p.y * (q.x * r.w - q.w * r.x) + p.w * (q.x * r.y - q.y * r.x);
    if (std::fabs(det) < 1e-9f) return false;
    const float a = ((q.y * r.w - q.w * r.y) - p.y * (r.w - q.w) + p.w * (r.y - q.y)) / det;
    const float b = (p.x * (r.w - q.w) - (q.x * r.w - q.w * r.x) + p.w * (q.x - r.x)) / det;
    const float c = (p.x * (q.y - r.y) - p.y * (q.x - r.x) + (q.x * r.y - q.y * r.x)) / det;
    // from ndc to pixels
    *out = { a * 2 / (float)width_, b * 2 / (float)height_, c - a - b };
    return true;
}

// Row by row: every edge and every plane is linear in x.
void Occlusion::fill(const std::vector<Screen> &poly, const Depth *planes, int count, float shrink) {
    float top = poly[0].y, bottom = poly[0].y, area = 0;
    for (size_t i = 0; i < poly.size(); ++i) {
        const Screen &p = poly[i], &q = poly[(i + 1) % poly.size()];
        top = std::min(top, p.y);
        bottom = std::max(bottom, p.y);
        area += p.x * q.y - q.x * p.y;
    }
    const float side = area < 0 ? -1.0f : 1.0f;
    const int first = (int)std::max(std::floor(top), 0.0f);
    const int last = (int)std::min(std::ceil(bottom), (float)height_);
    for (int row = first; row < last; ++row) {
        const float y = (float)row + 0.5f;
        float from = 0.5f, to = (float)width_ - 0.5f;
        for (size_t i = 0; i < poly.size() && from <= to; ++i) {
            const Screen &p = poly[i], &q = poly[(i + 1) % poly.size()];
            const float a = side * (p.y - q.y), b = side * (q.x - p.x);
            const float c = -(a * p.x + b * p.y) - shrink * (std::fabs(a) + std::fabs(b));
            if (a > 1e-9f) from = std::max(from, -(b * y + c) / a);
            else if (a < -1e-9f) to = std::min(to, -(b * y + c) / a);
            else if (b * y + c < 0) to = -1;
        }
        const int x0 = (int)std::ceil(from - 0.5f), x1 = (int)std::floor(to - 0.5f);
        float *out = &nearest_[(size_t)row * width_];
        for (int x = x0; x <= x1; ++x) {
            float depth = INFINITY;
            for (int k = 0; k < count; ++k) {
                const Depth &d = planes[k];
                depth = std::min(depth, d.a * ((float)x + 0.5f) + d.b * y + d.c -
                                        0.5f * (std::fabs(d.a) + std::fabs(d.b)));
            }
            out[x] = std::max(out[x], depth);
        }
    }
}

namespace {

// Andrew's monotone chain.
template <typename S> std::vector<S> hull_of(std::vector<S> p) {
    std::sort(p.begin(), p.end(), [](const S &a, const S &b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    if (p.size() < 3) return {};
    std::vector<S> h(p.size() * 2);
    size_t n = 0;
    const auto turns = [&](const S &c) {
        return (h[n - 1].x - h[n - 2].x) * (c.y - h[n - 2].y) - (h[n - 1].y - h[n - 2].y) * (c.x - h[n - 2].x);
    };
    for (size_t i = 0; i < p.size(); h[n++] = p[i++])
        while (n >= 2 && turns(p[i]) <= 0) --n;
    for (size_t i = p.size() - 1, lower = n + 1; i > 0; h[n++] = p[--i])
        while (n >= lower && turns(p[i - 1]) <= 0) --n;
    h.resize(n - 1);
    return h;
}

}  // namespace

void Occlusion::add_box(const Box &box) {
    const dai_vec3 eye = rotated(inverse(box.turn), eye_);
    float apart = 0;
    for (int i = 0; i < 3; ++i) {
        const float d = std::max({ axis(box.lo, i) - axis(eye, i), axis(eye, i) - axis(box.hi, i), 0.0f });
        apart += d * d;
    }
    if (apart <= BESIDE_EYE * BESIDE_EYE * near_ * near_) return;
    Point p[8];
    for (int i = 0; i < 8; ++i) p[i] = clip(corner(box, i));
    Depth planes[3];
    int faces = 0;
    for (int a = 0; a < 3; ++a) {
        const bool above = axis(eye, a) > axis(box.hi, a), below = axis(eye, a) < axis(box.lo, a);
        if (!above && !below) continue;
        const int bit = 1 << a, other = 1 << ((a + 1) % 3), third = 1 << ((a + 2) % 3);
        const int base = above ? bit : 0;
        if (depth_plane(p[base], p[base | other], p[base | third], &planes[faces])) ++faces;
    }
    if (!faces) return;
    std::vector<Screen> points;
    for (int i = 0; i < 8; ++i) {
        if (p[i].w >= near_) points.push_back(screen(p[i]));
        for (int bit = 1; bit < 8; bit <<= 1) {             // the twelve edges
            const int j = i | bit;
            if (j == i || (p[i].w >= near_) == (p[j].w >= near_)) continue;
            const float t = (near_ - p[i].w) / (p[j].w - p[i].w);
            points.push_back(screen({ p[i].x + t * (p[j].x - p[i].x), p[i].y + t * (p[j].y - p[i].y), near_ }));
        }
    }
    const std::vector<Screen> hull = hull_of(points);
    if (!hull.empty()) fill(hull, planes, faces, SHRINK);
}

void Occlusion::add_under_surface(dai_vec3 a, dai_vec3 b, dai_vec3 c) {
    const Point p[3] = { clip(a), clip(b), clip(c) };
    Depth plane;
    if (!depth_plane(p[0], p[1], p[2], &plane)) return;
    std::vector<Screen> poly;
    for (int i = 0; i < 3; ++i) {
        const Point &from = p[i], &to = p[(i + 1) % 3];
        if (from.w >= near_) poly.push_back(screen(from));
        if ((from.w >= near_) == (to.w >= near_)) continue;
        const float t = (near_ - from.w) / (to.w - from.w);
        poly.push_back(screen({ from.x + t * (to.x - from.x), from.y + t * (to.y - from.y), near_ }));
    }
    if (poly.size() >= 3) fill(poly, &plane, 1, 0.0f);
}

bool Occlusion::hides(const Box &box) const {
    float left = INFINITY, right = -INFINITY, top = INFINITY, bottom = -INFINITY, nearest = 0;
    for (int i = 0; i < 8; ++i) {
        const Point p = clip(corner(box, i));
        if (p.w < near_) return false;
        const Screen s = screen(p);
        left = std::min(left, s.x);
        right = std::max(right, s.x);
        top = std::min(top, s.y);
        bottom = std::max(bottom, s.y);
        nearest = std::max(nearest, 1 / p.w);
    }
    const int x0 = (int)std::max(std::floor(left), 0.0f), x1 = (int)std::min(std::ceil(right), (float)width_);
    const int y0 = (int)std::max(std::floor(top), 0.0f), y1 = (int)std::min(std::ceil(bottom), (float)height_);
    if (x0 >= x1 || y0 >= y1) return false;         // off screen is the frustum's business
    const float needed = nearest * NEARER_BY;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
            if (!(nearest_[(size_t)y * width_ + x] > needed)) return false;
    return true;
}

}  // namespace daicull
