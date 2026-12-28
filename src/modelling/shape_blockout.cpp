// The blockout primitives, booleans and modifiers, unchanged: a recipe part is
// the same daiblock::Solid an editor node would build.
#include "shapes.hpp"

#include "dai_modifier.h"

#include <cmath>

namespace daimodel {

namespace {

bool read_primitive(const Json &spec, daiblock::Shape &s, std::string *err) {
    static const char *kNames[] = { "box", "cylinder", "stairs", "arch", "wedge" };
    static const int kKinds[] = { daiblock::KIND_BOX, daiblock::KIND_CYLINDER, daiblock::KIND_STAIRS,
                                  daiblock::KIND_ARCH, daiblock::KIND_WEDGE };
    const std::string type = text(spec, "type");
    s.kind = daiblock::KIND_NONE;
    for (int i = 0; i < 5; ++i)
        if (type == kNames[i]) s.kind = kKinds[i];
    if (s.kind == daiblock::KIND_NONE) return fail(err, "csg operand: unknown primitive " + type);
    const V3 size = vector3(spec, "size", v3(1, 1, 1));
    s.size[0] = static_cast<float>(size.x);
    s.size[1] = static_cast<float>(size.y);
    s.size[2] = static_cast<float>(size.z);
    s.segments = integer(spec, "segments", s.segments);
    s.steps = integer(spec, "steps", s.steps);
    s.thickness = static_cast<float>(number(spec, "thickness", 0));
    return true;
}

// The turn of rotate_euler as the quaternion daiblock::transform takes: around x, then y, then z.
void turn_of(V3 degrees, float out[4]) {
    const double half = 3.14159265358979323846 / 360.0;
    const double cx = std::cos(degrees.x * half), sx = std::sin(degrees.x * half);
    const double cy = std::cos(degrees.y * half), sy = std::sin(degrees.y * half);
    const double cz = std::cos(degrees.z * half), sz = std::sin(degrees.z * half);
    out[0] = static_cast<float>(sx * cy * cz - cx * sy * sz);
    out[1] = static_cast<float>(cx * sy * cz + sx * cy * sz);
    out[2] = static_cast<float>(cx * cy * sz - sx * sy * cz);
    out[3] = static_cast<float>(cx * cy * cz + sx * sy * sz);
}

bool apply_booleans(const Json &spec, daiblock::Solid &solid, std::string *err) {
    const Json *list = spec.get("csg");
    for (size_t i = 0; list && i < list->size(); ++i) {
        const Json &entry = *list->at(i);
        const Json *operand = entry.get("shape");
        daiblock::Shape shape;
        if (!operand || !read_primitive(*operand, shape, err)) return fail(err, "csg entry needs a shape");
        const std::string op = text(entry, "op", "subtract");
        const daiblock::Op code = op == "union" ? daiblock::OP_UNION
                                  : op == "intersect" ? daiblock::OP_INTERSECT : daiblock::OP_SUBTRACT;
        const V3 at = vector3(entry, "at", v3(0, 0, 0));
        const float pos[3] = { static_cast<float>(at.x), static_cast<float>(at.y), static_cast<float>(at.z) };
        float rot[4];
        turn_of(vector3(entry, "rotate", v3(0, 0, 0)), rot);
        const float scale[3] = { 1, 1, 1 };
        solid = daiblock::csg(solid, daiblock::transform(daiblock::build(shape), pos, rot, scale), code);
    }
    return true;
}

bool read_modifier(const Json &spec, daimod::Mod &m, std::string *err) {
    const std::string type = text(spec, "type");
    if (type == "bevel") {
        m.type = daimod::MOD_BEVEL;
        m.amount = number(spec, "width", 0);
        m.count = integer(spec, "segments", 0);
        m.angle = number(spec, "angle", 0);
    } else if (type == "subdivide") {
        m.type = daimod::MOD_SUBDIVIDE;
        m.count = integer(spec, "level", 1);
        if (flag(spec, "smooth", true)) m.flags |= daimod::FLAG_SMOOTH;
    } else if (type == "solidify") {
        m.type = daimod::MOD_SOLIDIFY;
        m.amount = number(spec, "thickness", 0);
        m.param = number(spec, "shift", 0);
    } else if (type == "array") {
        m.type = daimod::MOD_ARRAY;
        m.count = integer(spec, "copies", 2);
        const V3 o = vector3(spec, "offset", v3(1, 0, 0));
        m.offset[0] = o.x; m.offset[1] = o.y; m.offset[2] = o.z;
        m.angle = number(spec, "rotation", 0);
        m.axis = integer(spec, "axis", 1);
        if (flag(spec, "relative", false)) m.flags |= daimod::FLAG_RELATIVE;
    } else if (type == "mirror") {
        m.type = daimod::MOD_MIRROR;
        m.axis = integer(spec, "axis", 0);
        m.amount = number(spec, "weld", 0);
    } else {
        return fail(err, "unknown modifier \"" + type + "\"");
    }
    return true;
}

} // namespace

bool finish_solid(const Json &spec, daiblock::Solid solid, TriMesh &out, std::string *err) {
    if (!apply_booleans(spec, solid, err)) return false;
    const Json *list = spec.get("modifiers");
    daimod::Stack stack;
    for (size_t i = 0; list && i < list->size(); ++i) {
        daimod::Mod m;
        if (!read_modifier(*list->at(i), m, err)) return false;
        stack.mods.push_back(m);
    }
    if (!stack.mods.empty()) solid = daimod::apply(stack, solid).solid;
    out = from_solid(solid);
    return true;
}

bool build_blockout(const Json &spec, const ShapeContext &, TriMesh &out, std::string *err) {
    daiblock::Shape shape;
    if (!read_primitive(spec, shape, err)) return false;
    return finish_solid(spec, daiblock::build(shape), out, err);
}

} // namespace daimodel
