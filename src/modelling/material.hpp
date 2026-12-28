// A model's material: .daitex surfaces and plain colours in layers, each with a
// mask that says where on the body it belongs. What a surface looks like is the
// .daitex graph's business; nothing here draws a pattern.
#ifndef DAI_MODELLING_MATERIAL_HPP
#define DAI_MODELLING_MATERIAL_HPP

#include "flow.hpp"
#include "mask.hpp"
#include "texture.hpp"

#include <map>
#include <string>
#include <vector>

namespace daimodel {

struct Layer {
    std::shared_ptr<const Texture> texture;   /* none = the plain values below */
    Projection projection;
    Flow       flow;                      /* paths the pattern runs along, or empty */
    double     relief = 1;                /* times the texture's own depth */
    V3         tint = v3(1, 1, 1);        /* times the texture's colour    */
    bool       has_color = false;
    V3         color = v3(1, 1, 1);
    double     roughness = -1, metallic = -1, charred = -1;   /* -1 = leave as it is */
    double     raise = 0;                 /* metres; negative digs in      */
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
    int                ramp_axis = -1;     /* the ramp runs along x, y or z of the part; -1 = along its UVs */
    double             transparency = 0;   /* glass: gradient materials only */
    double             thickness = 0;      /* metres of glass light crosses; above 0 it bends the view */
    double             refraction = 1.5;   /* refractive index of that glass */
    double             translucency = 0;   /* leaves: gradient and cutout materials */
    double             embers = 0;         /* how bright charred layers glow */
    /* A cutout: the parts of each picture to take, see cutout.hpp. */
    std::vector<const Json *> pictures;
    int                cutout_size = 512;  /* pixels per side of all of them together */

    bool cut() const { return !pictures.empty(); }

    /* Baked materials share the atlas, the others keep the generator's UVs. */
    bool baked() const { return gradient.empty() && !cut(); }

    bool glows() const;
    bool burns() const;                    /* some layer is charred */
    bool wants_form() const;               /* some layer lies where the shape puts it */
};

/* `place`: what the shape of the model does there, for the masks that ask (wants_form). */
Sample evaluate(const Material &m, V3 p, V3 normal, double texel, const Place *place = nullptr);

/* `base_dir` is where relative .daitex paths start. */
bool read_materials(const Json *table, const std::string &base_dir, const Skeleton &skeleton,
                    std::map<std::string, Material> &out, std::string *err);

} // namespace daimodel

#endif
