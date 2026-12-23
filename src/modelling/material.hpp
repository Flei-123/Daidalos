// A model's material: .daitex surfaces and plain colours in layers, each with a
// mask that says where on the body it belongs. What a surface looks like is the
// .daitex graph's business; nothing here draws a pattern.
#ifndef DAI_MODELLING_MATERIAL_HPP
#define DAI_MODELLING_MATERIAL_HPP

#include "texture.hpp"

#include <map>
#include <string>
#include <vector>

namespace daimodel {

struct Mask {
    bool     up = false, height = false, noise = false;
    double   up_lo = 0, up_hi = 1;        /* normal.y range         */
    double   y_lo = 0, y_hi = 1;          /* object space height    */
    double   noise_lo = 0, noise_hi = 1, noise_scale = 1;
    uint32_t seed = 1;
};

struct Layer {
    std::shared_ptr<const Texture> texture;   /* none = the plain values below */
    Projection projection;
    double     relief = 1;                /* times the texture's own depth */
    V3         tint = v3(1, 1, 1);        /* times the texture's colour    */
    bool       has_color = false;
    V3         color = v3(1, 1, 1);
    double     roughness = -1, metallic = -1;   /* -1 = leave as it is     */
    double     strength = 1;
    Mask       mask;
};

struct Material {
    std::string        name;
    V3                 color = v3(0.7, 0.7, 0.7);
    double             roughness = 0.8, metallic = 0;
    V3                 emissive = v3(0, 0, 0);
    std::vector<Layer> layers;
    /* Gradient materials are not baked: their parts keep the generator's UVs
     * (u = shade, v = base to tip) into a small ramp texture. */
    std::vector<V3>    gradient;

    bool glows() const;
};

Sample evaluate(const Material &m, V3 p, V3 normal, double texel);

/* `base_dir` is where relative .daitex paths start. */
bool read_materials(const Json *table, const std::string &base_dir, std::map<std::string, Material> &out,
                    std::string *err);

} // namespace daimodel

#endif
