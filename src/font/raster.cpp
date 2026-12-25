// Scanline fill of glyph outlines.
#include "outline.hpp"

#include <algorithm>
#include <cmath>

namespace daifont {
namespace {

// Scanline fill with vertical supersampling. Horizontal coverage is exact
// (analytic span ends), vertical is sampled.
//
// Two measured faults were fixed here, and both made text look thinner and
// duller than the same font in Unity:
//
// 1. COVERAGE WAS TRUNCATED PER SAMPLE ROW. The accumulator was integer and
//    each row added (uint16_t)(255/SS) - with SS=4 that is (int)63.75 = 63.
//    A fully covered pixel therefore reached 4*63 = 252, never 255: no glyph
//    in the UI was ever fully opaque. Measured against exact coverage the
//    error was -2 to -4 of 255 everywhere, and it hits the thin parts hardest
//    (at a quarter coverage, -4 of 64 is six percent of the stem). The
//    accumulator is a float now and rounds ONCE, at the end.
//
// 2. THE BLEND IS NOT GAMMA CORRECT AND CANNOT BE HERE. The swapchain is
//    B8G8R8A8_UNORM (see rhi_vulkan_window*.cpp), so the GPU mixes ENCODED
//    sRGB values, while light mixes linearly. For light text on a dark panel
//    that makes every partly covered pixel too dark - measured up to 28 of
//    255 for #D6D6D6 text on a #383838 panel, which is exactly the "washed
//    out" look. Fitting a' = a^(1/g) against the linear-correct result gives
//    g = 1.62 for bright text, 1.45 for dim text and 1.50 for text on a
//    button, all with an RMS residual near 2 of 255 - so one curve serves the
//    whole UI. GAMMA below is that curve, baked into the atlas once.
//
//    It is a DARK THEME correction. All three themes this editor ships are
//    dark (see dai_ui.cpp); on a light background the same curve would make
//    text too heavy, and the honest fix for that day is an sRGB swapchain,
//    not a second constant.
struct Edge { float x0, y0, x1, y1; int dir; };

}  // namespace

void flatten_quad(std::vector<Point> &out, Point a, Point c, Point b) {
    // adaptive: more segments when the control point is far from the chord
    float dx = a.x - 2 * c.x + b.x, dy = a.y - 2 * c.y + b.y;
    float dev = std::sqrt(dx * dx + dy * dy);
    int n = (int)std::ceil(std::sqrt(dev * 2.0f));
    if (n < 2) n = 2;
    if (n > 24) n = 24;
    for (int i = 1; i <= n; ++i) {
        float t = (float)i / (float)n, mt = 1.0f - t;
        out.push_back({ mt*mt*a.x + 2*mt*t*c.x + t*t*b.x,
                        mt*mt*a.y + 2*mt*t*c.y + t*t*b.y, true });
    }
}

void flatten_cubic(std::vector<Point> &out, Point a, Point c, Point d, Point b) {
    const float first = std::hypot(a.x - 2 * c.x + d.x, a.y - 2 * c.y + d.y);
    const float second = std::hypot(c.x - 2 * d.x + b.x, c.y - 2 * d.y + b.y);
    const int n = std::min(32, std::max(2, (int)std::ceil(std::sqrt(std::max(first, second) * 3.0f))));
    for (int i = 1; i <= n; ++i) {
        const float t = (float)i / (float)n, m = 1.0f - t;
        out.push_back({ m*m*m*a.x + 3*m*m*t*c.x + 3*m*t*t*d.x + t*t*t*b.x,
                        m*m*m*a.y + 3*m*m*t*c.y + 3*m*t*t*d.y + t*t*t*b.y, true });
    }
}

void rasterise(const std::vector<Contour> &contours, int w, int h, float ox, float oy,
               std::vector<uint8_t> &out) {
    out.assign((size_t)w * h, 0);
    if (!w || !h) return;

    std::vector<Edge> edges;
    for (const Contour &c : contours) {
        for (size_t i = 0; i < c.pts.size(); ++i) {
            Point a = c.pts[i], b = c.pts[(i + 1) % c.pts.size()];
            float ax = a.x - ox, ay = a.y - oy, bx = b.x - ox, by = b.y - oy;
            if (ay == by) continue;
            edges.push_back({ ax, ay, bx, by, ay < by ? 1 : -1 });
        }
    }
    if (edges.empty()) return;

    // 16 rather than 4: the atlas is rasterised once per font size, so the
    // cost is a few milliseconds at startup, and near horizontal edges - the
    // crossbar of an 'e', the top of an 'a' - stop stepping between four
    // discrete grey levels.
    const int SS = 16;
    const float GAMMA = 1.45f;          // measured, see the note above
    std::vector<float> xs;
    std::vector<int> dirs;
    std::vector<float> acc((size_t)w, 0.0f);

    for (int y = 0; y < h; ++y) {
        std::fill(acc.begin(), acc.end(), 0.0f);
        for (int s = 0; s < SS; ++s) {
            float sy = (float)y + ((float)s + 0.5f) / SS;
            xs.clear(); dirs.clear();
            for (const Edge &e : edges) {
                float y0 = std::min(e.y0, e.y1), y1 = std::max(e.y0, e.y1);
                if (sy < y0 || sy >= y1) continue;
                float t = (sy - e.y0) / (e.y1 - e.y0);
                xs.push_back(e.x0 + (e.x1 - e.x0) * t);
                dirs.push_back(e.dir);
            }
            if (xs.size() < 2) continue;
            // sort crossings together with their winding direction
            std::vector<int> idx(xs.size());
            for (size_t i = 0; i < idx.size(); ++i) idx[i] = (int)i;
            std::sort(idx.begin(), idx.end(), [&](int a, int b) { return xs[a] < xs[b]; });

            int winding = 0;
            for (size_t i = 0; i + 1 < idx.size(); ++i) {
                winding += dirs[idx[i]];
                if (winding == 0) continue;            // non zero winding rule
                float xa = xs[idx[i]], xb = xs[idx[i + 1]];
                if (xb <= 0.0f || xa >= (float)w) continue;
                xa = std::max(xa, 0.0f); xb = std::min(xb, (float)w);
                int ia = (int)xa, ib = (int)xb;
                // Coverage as a FRACTION of the pixel, summed exactly. The
                // old code turned each contribution into a byte here, and a
                // byte per sample row cannot represent a sixteenth of a pixel.
                const float SW = 1.0f / (float)SS;
                if (ia == ib) {
                    acc[(size_t)ia] += (xb - xa) * SW;
                } else {
                    acc[(size_t)ia] += ((float)(ia + 1) - xa) * SW;
                    for (int x = ia + 1; x < ib; ++x) acc[(size_t)x] += SW;
                    if (ib < w) acc[(size_t)ib] += (xb - (float)ib) * SW;
                }
            }
        }
        // Scanline y is in FONT space, where y grows upwards; the atlas is an
        // image, where it grows downwards. Writing row y straight out stores
        // every glyph upside down - which nobody noticed, because it was hidden
        // first behind text drawn as white boxes and then behind the letters H
        // and o, which are symmetric. A 'T' shows it instantly.
        uint8_t *row = &out[(size_t)(h - 1 - y) * w];
        for (int x = 0; x < w; ++x) {
            float c = acc[(size_t)x];
            if (c <= 0.0f) { row[x] = 0; continue; }
            if (c > 1.0f) c = 1.0f;
            // The gamma the blend cannot apply, applied once here. 1 stays 1
            // and 0 stays 0, so solid interiors are untouched - this only
            // changes the edge pixels, which is where the whole fault lived.
            c = std::pow(c, 1.0f / GAMMA);
            row[x] = (uint8_t)(c * 255.0f + 0.5f);
        }
    }
}

}  // namespace daifont
