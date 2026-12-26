// The shape registry: one builder per "type" a recipe can name. A new kind of
// geometry is a new builder and one line in shapes.cpp.
#ifndef DAI_MODELLING_SHAPES_HPP
#define DAI_MODELLING_SHAPES_HPP

#include "growth.hpp"
#include "path.hpp"

#include <string>

namespace daimodel {

class Bvh;

struct ShapeContext {
    const Skeleton &skeleton;
    /* The surface of the parts built before this one, or null: lets scattered
     * elements sit on a body without the recipe knowing where its skin is. */
    const Bvh      *surface = nullptr;
    /* The parts a shape names with "on", or null. */
    const TriMesh  *ground = nullptr;
    const Json     *displace = nullptr;   /* noise layers, for field shapes */
    const Growths  *growths = nullptr;    /* of the recipe, for shapes that name one with "growth" */
    int             pictures = 1;         /* in the cutout material of the shape */
    std::string     folder;               /* of the recipe, where the files a shape names begin */
};

using ShapeBuilder = bool (*)(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err);

bool build_shape(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err);

/* Field shapes displace while meshing; the caller must not do it again. */
bool displaces_in_field(const std::string &type);

bool build_blockout(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err);
bool build_loft(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err);
bool build_lathe(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err);
bool build_sdf(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err);
bool build_body(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err);
bool build_membrane(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err);
bool build_cushion(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err);
bool build_drape(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err);
bool build_plate(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err);
bool build_text(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err);
bool build_scatter(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err);
bool build_branches(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err);
bool build_fur(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err);

/* Turns a polygon shape into triangles after running spec["modifiers"]
 * through the blockout modifier stack. */
bool finish_solid(const Json &spec, daiblock::Solid solid, TriMesh &out, std::string *err);

} // namespace daimodel

#endif
