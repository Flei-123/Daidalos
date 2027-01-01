#include "painting.hpp"

#include "raster.hpp"

#include "../dai_parallel.hpp"
#include "../dai_png.hpp"

#include <algorithm>
#include <cmath>

namespace daihuman {

namespace {

const double COLOURED = 0.22;              /* saturation from which a pixel counts as dyed */

double brightness(const uint8_t *p) { return (p[0] * 0.3 + p[1] * 0.59 + p[2] * 0.11) / 255; }
double saturation(const uint8_t *p) {
    const int hi = std::max({ p[0], p[1], p[2] }), lo = std::min({ p[0], p[1], p[2] });
    return hi ? double(hi - lo) / hi : 0;
}

const uint8_t *pixel(const Bitmap &b, double u, double v) {
    const auto at = [](double t, int n) { return size_t(std::max(0, std::min(n - 1, int((t - std::floor(t)) * n)))); };
    return &b.rgba[(at(v, b.height) * size_t(b.width) + at(u, b.width)) * 4];
}

/* One probe per face, in its middle. */
template <class Fn> void probe(const ObjMesh &mesh, const Bitmap &b, const Fn &fn) {
    for (const auto &g : mesh.groups)
        for (const Quad &q : g.second) {
            double u = 0, v = 0;
            for (uint16_t t : q.uv) { u += mesh.uvs[t][0] / 4; v += mesh.uvs[t][1] / 4; }
            fn(pixel(b, u, v));
        }
}

double smooth(double v, double lo, double hi) {
    const double t = std::max(0.0, std::min(1.0, (v - lo) / (hi - lo)));
    return t * t * (3 - 2 * t);
}

/* The picture without its detail: means of blocks, read back smoothly. */
class Blurred {
public:
    explicit Blurred(const Bitmap &b) : w_((b.width + BLOCK - 1) / BLOCK), h_((b.height + BLOCK - 1) / BLOCK), mean_(size_t(w_ * h_) * 3) {
        daipar::for_rows(h_, [&](int y) {
            for (int x = 0; x < w_; ++x) {
                double sum[3] = {};
                int count = 0;
                for (int j = y * BLOCK; j < std::min(b.height, (y + 1) * BLOCK); ++j)
                    for (int i = x * BLOCK; i < std::min(b.width, (x + 1) * BLOCK); ++i, ++count)
                        for (int c = 0; c < 3; ++c) sum[c] += b.rgba[(size_t(j) * size_t(b.width) + size_t(i)) * 4 + size_t(c)];
                for (int c = 0; c < 3; ++c) mean_[size_t(y * w_ + x) * 3 + size_t(c)] = float(sum[c] / count);
            }
        });
    }
    double at(int x, int y, size_t c) const {
        const double fx = std::max(0.0, std::min(w_ - 1.001, (x + 0.5) / BLOCK - 0.5)), fy = std::max(0.0, std::min(h_ - 1.001, (y + 0.5) / BLOCK - 0.5));
        const int x0 = int(fx), y0 = int(fy), x1 = std::min(w_ - 1, x0 + 1), y1 = std::min(h_ - 1, y0 + 1);
        const auto m = [&](int i, int j) { return double(mean_[size_t(j * w_ + i) * 3 + c]); };
        const double tx = fx - x0, ty = fy - y0;
        return (m(x0, y0) * (1 - tx) + m(x1, y0) * tx) * (1 - ty) + (m(x0, y1) * (1 - tx) + m(x1, y1) * tx) * ty;
    }

private:
    static const int BLOCK = 24;
    int w_, h_;
    std::vector<float> mean_;
};

} // namespace

bool read_bitmap(const Archive &archive, const std::string &file, Bitmap *out, std::string *why) {
    Bytes bytes;
    if (!archive.read(file, &bytes, why)) return false;
    uint32_t w = 0, h = 0;
    char reason[128] = {};
    if (!daiimg::read_png(bytes.data(), bytes.size(), out->rgba, &w, &h, reason, sizeof reason)) {
        *why = file + ": " + reason;
        return false;
    }
    out->width = int(w);
    out->height = int(h);
    return true;
}

void mix_in(const Bitmap &from, double share, std::vector<float> *sum) {
    sum->resize(from.rgba.size(), 0);
    for (size_t i = 0; i < from.rgba.size(); ++i) (*sum)[i] += float(from.rgba[i] * share);
}

Bitmap from_sum(const std::vector<float> &sum, int width, int height) {
    Bitmap out;
    out.width = width;
    out.height = height;
    for (float v : sum) out.rgba.push_back(to_byte(v));
    return out;
}

/* Photographs of dark skin were taken in warm light and come out red as copper. What
 * brings the mean back to the hue that skin has in white light, by channel. */
V3 white_light(const Bitmap &skin) {
    const double RED_TO_GREEN = 1.45, GREEN_TO_BLUE = 1.36;
    double r = 1, g = 1, b = 1;
    for (size_t i = 0; i + 3 < skin.rgba.size(); i += 4) { r += skin.rgba[i]; g += skin.rgba[i + 1]; b += skin.rgba[i + 2]; }
    const double green = std::max(g, r / RED_TO_GREEN), blue = std::max(b, green / GREEN_TO_BLUE);
    return daimodel::v3(1, green / g, blue / b);
}

void tone(const Tone &tone, Bitmap *skin) {
    const Blurred blurred(*skin);
    const V3 white = white_light(*skin);
    const double tint[3] = { tone.tint.x * white.x, tone.tint.y * white.y, tone.tint.z * white.z };
    daipar::for_rows(skin->height, [&](int y) {
        for (int x = 0; x < skin->width; ++x)
            for (size_t c = 0; c < 3; ++c) {
                uint8_t &v = skin->rgba[(size_t(y) * size_t(skin->width) + size_t(x)) * 4 + c];
                const double base = blurred.at(x, y, c);
                v = to_byte((base + (v - base) * tone.contrast) * tint[c]);
            }
    });
}

namespace {

/* The mean of the skin just before the wrists and the ankles: what a palm has to go with. */
V3 beside_the_hands(const ObjMesh &body, const std::vector<double> &hands_and_feet, Bitmap *skin) {
    const double FROM = 0.002, TO = 0.05;
    V3 sum = daimodel::v3(0, 0, 0);
    double count = 0;
    each_pixel(body, hands_and_feet, skin, [&](int, double share, const uint8_t *p) {
        if (share < FROM || share > TO) return;
        sum = daimodel::add(sum, daimodel::v3(p[0], p[1], p[2]));
        count += 1;
    });
    return daimodel::mul(sum, 1 / std::max(1.0, count));
}

} // namespace

void calm_palms(const ObjMesh &body, const std::vector<double> &hands_and_feet, Bitmap *skin) {
    const double LIGHTER = 0.07, LEFT = 0.05;       /* than the arm, and the share of what goes beyond */
    const V3 arm = beside_the_hands(body, hands_and_feet, skin);
    const double rgb[3] = { arm.x, arm.y, arm.z };
    const double dark = 1 - smooth((rgb[0] + rgb[1] + rgb[2]) / (3 * 255), 0.35, 0.6);
    if (dark <= 0) return;
    each_pixel(body, hands_and_feet, skin, [&](int, double share, uint8_t *p) {
        const double here = dark * smooth(share, 0.0, 0.1), deep = smooth(share, 0.3, 1.0);
        for (int c = 0; c < 3; ++c) {
            const double most = rgb[c] * (1 + LIGHTER * deep);
            if (p[c] > most) p[c] = to_byte(p[c] + (most + (p[c] - most) * LEFT - p[c]) * here);
        }
    });
}

void shade_mouth(const ObjMesh &mesh, Bitmap *picture) {
    const double BACK = 0.3;
    double front = -1e9, back = 1e9;
    for (const V3 &p : mesh.points) { front = std::max(front, p.z); back = std::min(back, p.z); }
    std::vector<double> light;
    for (const V3 &p : mesh.points) light.push_back(1 - (1 - BACK) * smooth((front - p.z) / std::max(1e-9, front - back), 0.2, 0.9));
    const Bitmap before = *picture;
    each_pixel(mesh, light, picture, [&](int, double share, uint8_t *p) {
        const uint8_t *was = &before.rgba[size_t(p - picture->rgba.data())];
        for (int c = 0; c < 3; ++c) p[c] = to_byte(was[c] * share);
    });
}

void calm_iris(Bitmap *eye) {
    const double GREYER = 0.4, DARKER = 0.85, RED = 2.2;
    const double WHITE = 1.14;      // the published white of an eye is a mid grey: stone next to skin
    for (size_t i = 0; i + 3 < eye->rgba.size(); i += 4) {
        uint8_t *p = &eye->rgba[i];
        const double share = smooth(saturation(p), 0.12, 0.35), red = smooth(p[0] / (p[1] + 1.0), 1.3, RED);
        const double wanted[3] = { double(p[0]), p[1] * (1 - red) + 0.6 * p[0] * red, p[2] * (1 - red) + 0.34 * p[0] * red };
        const double grey = (wanted[0] + wanted[1] + wanted[2]) / 3;
        for (size_t c = 0; c < 3; ++c) p[c] = to_byte(p[c] * WHITE * (1 - share) + (wanted[c] + (grey - wanted[c]) * GREYER) * DARKER * share);
    }
}

/* Published hair is black here and blond there: brought closer together. */
const double EVEN = 0.62;

void recolour(V3 colour, bool everything, const ObjMesh &mesh, Bitmap *cloth) {
    double sum[2] = {}, count[2] = {};
    probe(mesh, *cloth, [&](const uint8_t *p) {
        if (p[3] < 128) return;
        const int dyed = saturation(p) > COLOURED;
        sum[dyed] += brightness(p);
        count[dyed] += 1;
    });
    const bool all = everything || count[1] < 0.25 * (count[0] + count[1]);
    const double mean = all ? (sum[0] + sum[1]) / std::max(1.0, count[0] + count[1]) : sum[1] / std::max(1.0, count[1]);
    const double target[3] = { colour.x * 255, colour.y * 255, colour.z * 255 };
    daipar::for_rows(cloth->height, [&](int y) {
        for (int x = 0; x < cloth->width; ++x) {
            uint8_t *p = &cloth->rgba[(size_t(y) * size_t(cloth->width) + size_t(x)) * 4];
            const double share = all ? 1 : smooth(saturation(p), COLOURED * 0.5, COLOURED * 1.2);
            double light = std::min(2.2, brightness(p) / std::max(0.02, mean));
            if (everything) light = std::pow(light, EVEN);
            for (size_t c = 0; c < 3; ++c) p[c] = to_byte(p[c] * (1 - share) + target[c] * light * share);
        }
    });
}

bool has_holes(const ObjMesh &mesh, const Bitmap &picture) {
    size_t holes = 0, all = 0;
    probe(mesh, picture, [&](const uint8_t *p) { ++all; holes += p[3] < 200; });
    return holes * 100 > all;
}

} // namespace daihuman
