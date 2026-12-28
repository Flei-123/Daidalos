// Bakes the fine surfaces and their procedural materials into base colour,
// ORM and normal maps of the low poly mesh.
#ifndef DAI_MODELLING_BAKE_HPP
#define DAI_MODELLING_BAKE_HPP

#include "bvh.hpp"
#include "material.hpp"

namespace daimodel {

struct BakeSource {
    const Bvh      *high = nullptr;     /* the fine surface of one part */
    const Material *material = nullptr;
};

struct BakeInput {
    const TriMesh                 *low = nullptr;    /* with uv and normals      */
    const std::vector<uint32_t>   *source_of = nullptr; /* per low triangle      */
    const std::vector<BakeSource> *sources = nullptr;
    const Bvh                     *occluders = nullptr; /* everything, for AO    */
    const Form                    *form = nullptr;      /* everything, where some material asks */
    int                            size = 1024;
    int                            ao_rays = 16;        /* 0 switches AO off     */
    double                         normal_strength = 1;
};

struct Maps {
    int                  size = 0;
    std::vector<uint8_t> base, orm, normal;   /* rgba, row 0 = v 0 */
    std::vector<uint8_t> emissive;            /* empty when nothing glows */
};

Maps bake(const BakeInput &in);

/* Copies covered texels outwards, `rounds` texels far, and marks them covered. */
void dilate(Maps &maps, std::vector<uint8_t> &covered, int rounds);

} // namespace daimodel

#endif
