// Running a graph: float surfaces for the modelling baker, 8 bit maps for the
// renderer.
#ifndef DAI_DAITEX_BAKE_HPP
#define DAI_DAITEX_BAKE_HPP

#include "graph.hpp"
#include "image.hpp"

namespace daitex {

/* One output: an image, or one value everywhere. */
struct Field {
    Image image;
    float flat[3] = { 0, 0, 0 };

    bool  is_flat() const { return image.size == 0; }
    float at(size_t pixel, int c = 0) const {
        return is_flat() ? flat[c] : image.px[pixel * image.channels + (image.channels == 3 ? c : 0)];
    }
    /* u, v in tiles, wrapped. */
    float sample(float u, float v, int c = 0) const {
        if (is_flat()) return flat[c];
        return View(image, c).bilinear(u * (float)image.size, v * (float)image.size);
    }
};

struct Surface {
    uint32_t size = 0;
    float    tiling_m = 1.0f, relief_m = 0.0f;
    Field    base_color, occlusion, roughness, metallic, height, emissive;
    Field    opacity;
    Field    normal;              /* flat (0.5, 0.5, 1) when the graph has none */
    bool     glows = false;       /* the graph has an emissive output */
};

/* Runs every node an output needs. */
bool evaluate(const Graph &g, Surface *out);

struct Bake {
    uint32_t size = 0;
    std::vector<uint8_t> base_color;   /* RGBA8, sRGB; alpha = opacity        */
    std::vector<uint8_t> orm;          /* RGBA8, linear: R=AO G=rough B=metal  */
    std::vector<uint8_t> normal;       /* RGBA8, linear, tangent space, +Y up  */
    std::vector<uint8_t> emissive;     /* RGBA8, sRGB; empty when nothing glows */
    std::vector<uint8_t> detail;       /* RGBA8, linear: R, G lean, B brightness.
                                          A "detail" graph has this one alone */
};

bool bake(const Graph &g, Bake *out);

} // namespace daitex

#endif
