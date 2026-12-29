// Parts: shapes, then displacement, placement, instancing and mirroring, then
// the triangle budget.
#include "asset.hpp"

#include "displace.hpp"
#include "noise.hpp"
#include "recipe_like.hpp"
#include "shapes.hpp"
#include "simplify.hpp"
#include "skin.hpp"

#include <algorithm>
#include <cmath>
#include <memory>

namespace daimodel {

namespace {

const double kCrease = 50;
const double kGoldenDegrees = 137.50776405003785;

/* Copies arranged around the Y axis, climbing and shrinking: branches of a
 * conifer, petals, spiral stairs of any part. Of those `share` are there, each at
 * its height among all, but turned as if the others had never been: leaving out
 * every so many of a spiral leaves whole sides bare. */
TriMesh spiral(const TriMesh &source, const Json &spec, double share) {
    const int count = std::max(1, std::min(2000, integer(spec, "count", 8)));
    double y0 = 0, y1 = 0, s0 = 1, s1 = 1, p0 = 0, p1 = 0, r0 = 0, r1 = 0;
    range(spec, "height", &y0, &y1);
    range(spec, "scale", &s0, &s1);
    range(spec, "pitch", &p0, &p1);
    range(spec, "radius", &r0, &r1);
    const double step = number(spec, "angle_step", kGoldenDegrees), jitter = number(spec, "jitter", 0);
    const uint32_t seed = static_cast<uint32_t>(integer(spec, "seed", 1));
    TriMesh out;
    int turn = 0;
    for (int i = 0; i < count; ++i) {
        if (std::floor((i + 1) * share) == std::floor(i * share)) continue;
        const double t = count > 1 ? static_cast<double>(i) / (count - 1) : 0;
        auto rnd = [&](int k) { return (hash01(hash3(i, k, 3, seed)) * 2 - 1) * jitter; };
        const double size = (s0 + (s1 - s0) * t) * (1 + 0.25 * rnd(1));
        const double yaw = turn++ * step + 30 * rnd(2);
        TriMesh copy = source;
        transform(copy, v3(0, 0, 0), v3(p0 + (p1 - p0) * t + 12 * rnd(3), 0, 0), v3(size, size, size));
        const V3 offset = rotate_euler(v3(0, y0 + (y1 - y0) * t + 0.08 * rnd(4), r0 + (r1 - r0) * t),
                                       v3(0, yaw, 0));
        transform(copy, offset, v3(0, yaw, 0), v3(1, 1, 1));
        append(out, copy);
    }
    return out;
}

/* The same thing again at other places: wheels, table legs, cushions. */
bool copies(TriMesh &m, const Json &list, std::string *err) {
    TriMesh out;
    for (size_t i = 0; i < list.size(); ++i) {
        const Json &spec = *list.at(i);
        const bool place = spec.type == Json::OBJECT;
        if (!place && spec.size() != 3) return fail(err, "copies are [x,y,z] or { at, rotate, scale }");
        TriMesh copy = m;
        transform(copy, place ? vector3(spec, "at", v3(0, 0, 0)) : vector3(&spec, v3(0, 0, 0)),
                  place ? vector3(spec, "rotate", v3(0, 0, 0)) : v3(0, 0, 0),
                  place ? vector3(spec, "scale", v3(1, 1, 1)) : v3(1, 1, 1));
        append(out, copy);
    }
    m = out;
    return true;
}

/* The twin across x = 0, bound to the twin joints. */
TriMesh mirrored(const TriMesh &source, const Skeleton &sk) {
    TriMesh out = source;
    transform(out, v3(0, 0, 0), v3(0, 0, 0), v3(-1, 1, 1));
    for (Weights &w : out.skin)
        for (int k = 0; k < 4; ++k) {
            if (w.weight[k] <= 0 || w.joint[k] >= sk.joints.size()) continue;
            const int twin = sk.find(mirrored_name(sk.joints[w.joint[k]].name));
            if (twin >= 0) w.joint[k] = static_cast<uint8_t>(twin);
        }
    return out;
}

/* Before mirroring, so that the twin follows the twin joint. */
bool bind_single_joint(const Json &part, const Skeleton &sk, TriMesh &m, std::string *err) {
    const std::string rigid = text(part, "rigid");
    if (rigid.empty()) return true;
    const int joint = sk.find(rigid);
    if (joint < 0) return fail(err, "rigid: unknown joint " + rigid);
    bind_rigid(m, joint);
    return true;
}

bool read_binding(const Json &part, const Skeleton &sk, Piece &piece, std::string *err) {
    const Json *leaders = part.get("follow");
    for (size_t i = 0; leaders && i < leaders->size(); ++i) piece.follow.push_back(leaders->at(i)->string());
    piece.reach = number(part, "reach", piece.reach);
    piece.soften = std::max(0, integer(part, "soften", piece.soften));
    piece.shades = flag(part, "shades", piece.shades);
    const Json *bind = part.get("bind");
    for (size_t i = 0; bind && i < bind->size(); ++i) {
        const std::string name = bind->at(i)->string();
        const int joint = sk.find(name);
        if (joint < 0) return fail(err, "bind: unknown joint " + name);
        piece.bind.push_back(joint);
        /* binding is by distance, so naming one side may safely allow both */
        const int twin = sk.find(mirrored_name(name));
        if (twin >= 0 && twin != joint) piece.bind.push_back(twin);
    }
    return true;
}

/* An atlas is baked for the model at its finest, so its parts are in every level. */
bool read_levels(const Json &part, const Recipe &recipe, Piece &piece, std::string *err) {
    const Json *levels = part.get("levels");
    if (!levels) return true;
    const int coarsest = static_cast<int>(recipe.lods.size());
    double first = 0, last = coarsest;
    range(part, "levels", &first, &last);
    if (first < 0 || last < first || last > coarsest)
        return fail(err, piece.part + ": \"levels\" is [first, last] of 0.." + std::to_string(coarsest));
    if (piece.material->baked()) return fail(err, piece.part + ": \"levels\" needs a gradient or cutout material");
    piece.first_level = static_cast<int>(first);
    piece.last_level = static_cast<int>(last);
    return true;
}

const Json *displacement_of(const Json &shape, const Json &part) {
    const Json *layers = shape.get("displace") ? shape.get("displace") : part.get("displace");
    return layers && layers->size() ? layers : nullptr;
}

bool place(TriMesh &m, const Json &shape, const Json &part, const Skeleton &sk, std::string *err) {
    if (m.nrm.empty()) compute_normals(m, number(shape, "crease", kCrease));
    const Json *noise = displacement_of(shape, part);
    if (noise && !displaces_in_field(text(shape, "type"))) {
        displace_vertices(m, *noise);
        compute_normals(m, number(shape, "crease", kCrease));
    }
    for (const Json *spec : { &shape, &part })
        transform(m, vector3(*spec, "at", v3(0, 0, 0)), vector3(*spec, "rotate", v3(0, 0, 0)),
                  vector3(*spec, "scale", v3(1, 1, 1)));
    if (const Json *s = part.get("spiral")) m = spiral(m, *s, number(part, "keep", 1));
    const Json *list = part.get("copies");
    if (list && list->size() && !copies(m, *list, err)) return false;
    if (flag(part, "mirror", false)) append(m, mirrored(m, sk));
    return true;
}

/* What a shape rests on. */
struct Below {
    const Bvh     *surface = nullptr;    /* everything built so far */
    const TriMesh *ground = nullptr;     /* the parts it names with "on" */
};

bool build_piece(const Recipe &recipe, const Json &part, const Json &shape, const Below &below,
                 Piece &piece, std::string *err) {
    piece.part = text(part, "name", "part");
    const std::string material = text(shape, "material", text(part, "material", "default").c_str());
    auto found = recipe.materials.find(material);
    if (found == recipe.materials.end()) return fail(err, piece.part + ": unknown material " + material);
    piece.material = &found->second;
    piece.fur = text(shape, "type") == "fur";
    if (!read_levels(part, recipe, piece, err)) return false;
    const ShapeContext ctx{ recipe.skeleton, below.surface, below.ground, displacement_of(shape, part), &recipe.growths,
                            static_cast<int>(std::max<size_t>(1, piece.material->pictures.size())), recipe.folder };
    if (!build_shape(shape, ctx, piece.high, err)) return fail(err, piece.part + ": " + *err);
    if (piece.high.empty()) return fail(err, piece.part + ": the shape produced no triangles");
    if (!bind_single_joint(part, recipe.skeleton, piece.high, err)) return false;
    if (!place(piece.high, shape, part, recipe.skeleton, err)) return fail(err, piece.part + ": " + *err);
    piece.low = piece.high;
    const int budget = integer(shape, "triangles", integer(part, "triangles", 0));
    if (budget > 0 && piece.high.triangle_count() > static_cast<size_t>(budget)) {
        piece.low = simplify(piece.high, budget);
        compute_normals(piece.low, number(shape, "crease", 70));
    }
    return read_binding(part, recipe.skeleton, piece, err);
}

bool wants_surface(const Json &shape) { return shape.get("on") || flag(shape, "on_surface", false); }

/* The skin of the earlier parts a shape names, twins included. */
bool ground_of(const Json &shape, const std::vector<Piece> &earlier, TriMesh &out, std::string *err) {
    const Json *names = shape.get("on");
    for (size_t i = 0; names && i < names->size(); ++i) {
        const std::string &name = names->at(i)->string();
        const size_t before = out.idx.size();
        for (const Piece &p : earlier)
            if (p.part == name) append(out, p.high);
        if (out.idx.size() == before) return fail(err, "on: no earlier part is named " + name);
    }
    return true;
}

} // namespace

bool build_pieces(const Recipe &recipe, std::vector<Piece> &out, std::string *err) {
    TriMesh so_far;                       /* what scattered elements sit on */
    if (recipe.people) out = *recipe.people;
    for (const Piece &p : out) if (!p.material->picture->holes) append(so_far, p.high);
    for (size_t i = 0; recipe.parts && i < recipe.parts->size(); ++i) {
        Json part;
        if (!complete_part(*recipe.parts, i, part, err)) return false;
        const Json *list = part.get("shapes");
        const size_t count = list ? list->size() : 1;
        for (size_t s = 0; s < count; ++s) {
            const Json *shape = list ? list->at(s) : part.get("shape");
            if (!shape) return fail(err, "part " + text(part, "name") + " has no shape");
            std::unique_ptr<Bvh> surface;
            if (wants_surface(*shape) && !so_far.empty()) surface.reset(new Bvh(so_far));
            TriMesh ground;
            if (!ground_of(*shape, out, ground, err)) return false;
            Piece piece;
            if (!build_piece(recipe, part, *shape, { surface.get(), &ground }, piece, err)) return false;
            if (piece.in_level(0)) append(so_far, piece.high);
            out.push_back(std::move(piece));
        }
    }
    return true;
}

} // namespace daimodel
