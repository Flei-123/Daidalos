// "sdf": blended primitives given explicitly. "body": the same, with a tapered
// capsule grown along every bone of the skeleton.
#include "shapes.hpp"

#include "displace.hpp"
#include "sdf.hpp"

namespace daimodel {

namespace {

bool read_node(const Json &j, double smooth, SdfNode &n, std::string *err) {
    const std::string type = text(j, "shape", "sphere");
    const std::string op = text(j, "op", "union");
    n.op = op == "subtract" ? SdfOp::Subtract : op == "intersect" ? SdfOp::Intersect : SdfOp::Union;
    n.smooth = number(j, "smooth", smooth);
    if (type == "sphere") {
        n.kind = SdfKind::Sphere;
        n.a = vector3(j, "at", v3(0, 0, 0));
        n.ra = number(j, "radius", 0.5);
    } else if (type == "capsule") {
        n.kind = SdfKind::Capsule;
        n.a = vector3(j, "a", v3(0, 0, 0));
        n.b = vector3(j, "b", v3(0, 1, 0));
        n.ra = number(j, "radius", 0.2);
        n.rb = number(j, "radius_end", n.ra);
    } else if (type == "ellipsoid" || type == "box") {
        n.kind = type == "box" ? SdfKind::Box : SdfKind::Ellipsoid;
        n.a = vector3(j, "at", v3(0, 0, 0));
        n.radii = vector3(j, type == "box" ? "half" : "radii", v3(0.5, 0.5, 0.5));
        n.ra = number(j, "round", 0);
        n.rotate = vector3(j, "rotate", v3(0, 0, 0));
    } else {
        return fail(err, "unknown sdf shape \"" + type + "\"");
    }
    return true;
}

bool read_nodes(const Json &spec, Field &field, std::string *err) {
    const Json *list = spec.get("nodes");
    for (size_t i = 0; list && i < list->size(); ++i) {
        SdfNode n;
        if (!read_node(*list->at(i), number(spec, "blend", 0.1), n, err)) return false;
        field.nodes.push_back(n);
    }
    return true;
}

bool mesh_field(const Json &spec, const ShapeContext &ctx, Field &field, TriMesh &out, std::string *err) {
    if (field.nodes.empty()) return fail(err, "the field has no shapes");
    if (const Json *layers = ctx.displace) {
        field.offset = [layers](V3 p) { return displacement(*layers, p); };
        field.offset_reach = displacement_reach(*layers);
    }
    out = polygonise(field, number(spec, "cell", 0.05));
    return out.empty() ? fail(err, "the field has no surface (shapes smaller than \"cell\"?)") : true;
}

/* Which joints grow flesh: the listed ones with their descendants, or all. */
std::vector<bool> selected_joints(const Json &spec, const Skeleton &sk, std::string *err, bool *ok) {
    const Json *list = spec.get("bones");
    std::vector<bool> pick(sk.joints.size(), list == nullptr);
    *ok = true;
    for (size_t i = 0; list && i < list->size(); ++i) {
        const int j = sk.find(list->at(i)->string());
        if (j < 0) { *ok = fail(err, std::string("body names the unknown joint ") + list->at(i)->string()); break; }
        pick[j] = true;
    }
    return pick;
}

} // namespace

bool build_sdf(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err) {
    Field field;
    if (!read_nodes(spec, field, err)) return false;
    return mesh_field(spec, ctx, field, out, err);
}

bool build_body(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err) {
    const Skeleton &sk = ctx.skeleton;
    if (sk.empty()) return fail(err, "a body needs a skeleton");
    bool ok = true;
    const std::vector<bool> pick = selected_joints(spec, sk, err, &ok);
    if (!ok) return false;
    const double blend = number(spec, "blend", 0.1), scale = number(spec, "thickness", 1.0);
    Field field;
    for (size_t i = 0; i < sk.joints.size(); ++i) {
        const Joint &child = sk.joints[i];
        if (child.parent < 0 || !pick[i]) continue;
        const Joint &parent = sk.joints[child.parent];
        SdfNode n;
        n.kind = SdfKind::Capsule;
        n.a = parent.pos;
        n.b = child.pos;
        n.ra = parent.radius * scale;
        n.rb = child.radius * scale;
        n.smooth = blend;
        field.nodes.push_back(n);
    }
    if (!read_nodes(spec, field, err)) return false;
    return mesh_field(spec, ctx, field, out, err);
}

} // namespace daimodel
