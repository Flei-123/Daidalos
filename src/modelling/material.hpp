// Procedural PBR materials written as data. They are functions of the 3D
// position, so they have no seams and need no UVs until they are baked.
#ifndef DAI_MODELLING_MATERIAL_HPP
#define DAI_MODELLING_MATERIAL_HPP

#include "json_read.hpp"

#include <map>
#include <string>
#include <vector>

namespace daimodel {

enum class Pattern { Flat, Fbm, Ridged, Cells, Scales };

struct Mask {
    bool   up = false, height = false, noise = false;
    double up_lo = 0, up_hi = 1;          /* normal.y range         */
    double y_lo = 0, y_hi = 1;            /* object space height    */
    double noise_lo = 0, noise_hi = 1, noise_scale = 1;
};

struct Layer {
    Pattern pattern = Pattern::Flat;
    double  scale = 1;                    /* metres per feature     */
    V3      stretch = v3(1, 1, 1);
    int     octaves = 4;
    uint32_t seed = 1;
    double  lo = 0, hi = 1;               /* pattern value window   */
    bool    invert = false;
    bool    has_color = false;
    V3      color = v3(1, 1, 1);
    double  strength = 1;
    double  vary = 0;                     /* per cell brightness    */
    double  roughness = -1, metallic = -1;
    double  height = 0;                   /* metres, feeds normals  */
    Mask    mask;
};

struct Material {
    std::string        name;
    V3                 color = v3(0.5, 0.5, 0.5);
    double             roughness = 0.8, metallic = 0;
    V3                 emissive = v3(0, 0, 0);
    std::vector<Layer> layers;
    /* Gradient materials are not baked: their parts keep the generator's UVs
     * (u = shade, v = base to tip) into a small ramp texture. */
    std::vector<V3>    gradient;
};

struct Sample {
    V3     color;
    double roughness = 0.8, metallic = 0, height = 0;
};

Sample evaluate(const Material &m, V3 p, V3 normal);

bool read_materials(const Json *table, std::map<std::string, Material> &out, std::string *err);

} // namespace daimodel

#endif
