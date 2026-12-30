// Turns pieces into draw calls: skin weights, one baked atlas for everything
// with a procedural material, ramp textures for gradient materials, LODs.
#include "asset.hpp"

#include "coplanar.hpp"
#include "cutout.hpp"
#include "levels.hpp"
#include "morphs.hpp"
#include "ramp.hpp"
#include "skin.hpp"
#include "unwrap.hpp"

#include <algorithm>
#include <cmath>
#include <memory>

namespace daimodel {

namespace {

const int kPlainWorn = 512;     /* texels for worn things without a picture: they still get their shade */

bool follow_leaders(const std::vector<Piece> &pieces, size_t index, TriMesh &m, std::string *err) {
    TriMesh leaders;
    for (const std::string &name : pieces[index].follow) {
        const size_t before = leaders.triangle_count();
        for (size_t i = 0; i < index; ++i)
            if (pieces[i].part == name) append(leaders, pieces[i].low);
        if (leaders.triangle_count() == before)
            return fail(err, pieces[index].part + ": follows " + name + ", which is no earlier part");
    }
    follow_skin(m, leaders, pieces[index].reach);
    return true;
}

/* What sits on a face moves with it: a scar, a drop, hair grown by the recipe. */
void follow_morphs(const std::vector<Piece> &pieces, size_t index, TriMesh &m) {
    for (const std::string &name : pieces[index].follow)
        for (size_t i = 0; i < index; ++i)
            if (pieces[i].part == name) take_morphs(pieces[i].low, pieces[index].reach, m);
}

bool skin_pieces(const Recipe &recipe, std::vector<Piece> &pieces, std::string *err) {
    for (size_t i = 0; i < pieces.size(); ++i) {
        TriMesh &m = pieces[i].low;
        if (recipe.skeleton.empty()) { m.skin.clear(); continue; }
        if (m.skin.empty()) bind_skin(m, recipe.skeleton, pieces[i].bind, pieces[i].soften);
        if (!follow_leaders(pieces, i, m, err)) return false;
        if (!pieces[i].follow.empty()) follow_morphs(pieces, i, m);
        if (pieces[i].fur) stiffen_bodies(m);
    }
    return true;
}

void check_parts(const std::vector<Piece> &pieces, Model &out) {
    for (size_t i = 0; i < pieces.size();) {
        TriMesh merged;
        PartReport report;
        report.name = pieces[i].part;
        report.worn = pieces[i].material->worn();
        for (; i < pieces.size() && pieces[i].part == report.name; ++i) {
            append(merged, pieces[i].low);
            report.high_triangles += pieces[i].high.triangle_count();
        }
        merged.uv.clear();   /* generator UVs are not the final mapping */
        report.check = check_mesh(merged);
        out.parts.push_back(report);
    }
}

void check_layers(const std::vector<Piece> &pieces, Model &out) {
    std::vector<NamedMesh> parts;
    for (const Piece &p : pieces)
        if (!p.fur && p.in_level(0)) parts.push_back({ p.part, p.low });
    out.through = parts_through(parts);
}

/* Of two parts that share a visible plane the one listed later keeps it. */
int settle_planes(std::vector<Piece> &pieces) {
    std::vector<TriMesh *> meshes;
    std::vector<size_t> order;
    size_t part = 0;
    for (size_t i = 0; i < pieces.size(); ++i) {
        if (i && pieces[i].part != pieces[i - 1].part) ++part;
        if (pieces[i].fur || !pieces[i].in_level(0)) continue;
        meshes.push_back(&pieces[i].low);
        order.push_back(part);
    }
    return settle_shared_planes(meshes, order);
}

/* What the shape does to the surface, if some material asks. `solid` keeps the bodies it reads. */
std::unique_ptr<Form> form_of(const std::vector<Piece> &pieces, TriMesh &solid) {
    bool wanted = false;
    for (const Piece &p : pieces) wanted = wanted || p.material->wants_form();
    if (!wanted) return nullptr;
    for (const Piece &p : pieces)
        if ((p.material->baked() || p.material->worn()) && !p.fur && p.in_level(0)) append(solid, p.high);
    std::unique_ptr<Form> form(new Form(solid));
    for (const Piece &p : pieces)
        for (const Layer &l : p.material->layers)
            if (l.mask.worn.runs > 0) form->prepare(l.mask.worn.style);
    return form;
}

bool baked_surface(const Recipe &recipe, const std::vector<Piece> &pieces, const Bvh &occluders,
                   Model &out, std::string *err) {
    Surface surface;
    surface.name = recipe.name;
    std::vector<uint32_t> source_of;
    std::vector<std::unique_ptr<Bvh>> trees;
    std::vector<BakeSource> sources;
    for (const Piece &p : pieces) {
        if (!p.material->baked()) continue;
        source_of.insert(source_of.end(), p.low.triangle_count(), static_cast<uint32_t>(sources.size()));
        trees.emplace_back(new Bvh(p.high));
        sources.push_back({ trees.back().get(), p.material });
        append(surface.mesh, p.low);
        if (p.material->burns()) surface.charred = 1;       /* the map says where and how far */
        surface.embers = std::max(surface.embers, p.material->embers);
    }
    if (sources.empty()) return true;
    if (!unwrap(surface.mesh, recipe.texture_size, err)) return false;
    BakeInput in;
    in.low = &surface.mesh;
    in.source_of = &source_of;
    in.sources = &sources;
    in.occluders = &occluders;
    TriMesh solid;
    const std::unique_ptr<Form> form = form_of(pieces, solid);
    in.form = form.get();
    in.size = recipe.texture_size;
    in.ao_rays = recipe.ao_rays;
    surface.maps = bake(in);
    out.surfaces.push_back(std::move(surface));
    return true;
}

/* One draw call per worn material, on the UVs it was published with. */
void worn_surfaces(const Recipe &recipe, const std::vector<Piece> &pieces, const Bvh &occluders, Model &out) {
    std::vector<const Material *> done;
    for (const Piece &first : pieces) {
        const Material *m = first.material;
        if (!m->worn() || std::find(done.begin(), done.end(), m) != done.end()) continue;
        done.push_back(m);
        Surface surface;
        surface.name = m->name;
        surface.nature = m->nature;
        surface.moisture = m->moisture;
        surface.cutoff = m->picture->holes ? kCutoff : 0;
        for (const Piece &p : pieces) if (p.material == m) append(surface.mesh, p.low);
        const std::vector<uint32_t> source_of(surface.mesh.triangle_count(), 0);
        const std::vector<BakeSource> sources{ { nullptr, m } };
        TriMesh solid;
        const std::unique_ptr<Form> form = m->wants_form() ? form_of(pieces, solid) : nullptr;
        BakeInput in;
        in.low = &surface.mesh;
        in.source_of = &source_of;
        in.sources = &sources;
        in.occluders = &occluders;
        in.form = form.get();
        in.size = std::min(recipe.texture_size, std::max(m->picture->width, kPlainWorn));
        in.ao_rays = first.shades ? recipe.ao_rays : 0;
        surface.maps = bake(in);
        out.surfaces.push_back(std::move(surface));
    }
}

bool dress(const Recipe &recipe, const Material &m, Surface &out, std::string *err) {
    out.roughness = m.roughness;
    out.metallic = m.metallic;
    out.emissive = m.emissive;
    out.transparency = m.transparency;
    out.thickness = m.thickness;
    out.refraction = m.refraction;
    out.translucency = m.translucency;
    if (!m.cut()) { out.maps = ramp_maps(m); return true; }
    out.cutoff = kCutoff;
    return photograph(recipe, m, out.maps, err);
}

/* What is drawn with one gradient or cutout: one draw call. */
struct Group {
    const Material       *material = nullptr;
    TriMesh               thinned;      /* in every level, with fewer triangles from one to the next */
    std::vector<TriMesh>  authored;     /* per level, the parts that name theirs */
};

using Groups = std::map<std::string, Group>;

Groups unbaked_groups(const std::vector<Piece> &pieces, size_t levels) {
    Groups groups;
    for (const Piece &p : pieces) {
        if (p.material->baked() || p.material->worn()) continue;
        Group &group = groups[p.material->name];
        group.material = p.material;
        group.authored.resize(levels);
        const TriMesh mesh = with_ramp_uv(p.low, *p.material);
        if (!p.authored()) { append(group.thinned, mesh); continue; }
        for (size_t level = 0; level < levels; ++level)
            if (p.in_level(static_cast<int>(level))) append(group.authored[level], mesh);
    }
    return groups;
}

TriMesh coarser_by(const TriMesh &full, double ratio) {
    return coarser(full, std::max<size_t>(4, std::llround(full.triangle_count() * ratio)));
}

/* The renderer draws a stand-in for a surface without triangles; this one is not seen. */
TriMesh nothing_to_see() {
    TriMesh m;
    m.pos.assign(3, v3(0, 0, 0));
    m.nrm.assign(3, v3(0, 1, 0));
    m.uv.assign(3, Uv{ { 0, 0 } });
    m.idx = { 0, 1, 2 };
    return m;
}

Surface group_surface(const Group &group, size_t level, double ratio) {
    Surface out;
    out.name = group.material->name;
    if (!group.thinned.empty()) out.mesh = level ? coarser_by(group.thinned, ratio) : group.thinned;
    append(out.mesh, group.authored[level]);
    if (out.mesh.empty()) out.mesh = nothing_to_see();
    return out;
}

bool unbaked_surfaces(const Recipe &recipe, const Groups &groups, Model &out, std::string *err) {
    for (const auto &entry : groups) {
        Surface s = group_surface(entry.second, 0, 1);
        if (!dress(recipe, *entry.second.material, s, err)) return false;
        out.surfaces.push_back(std::move(s));
    }
    return true;
}

/* Same order as the full surfaces: the baked one, if any, the worn ones, then the groups. */
void build_lods(const Recipe &recipe, const Groups &groups, Model &out) {
    for (size_t i = 0; i < recipe.lods.size(); ++i) {
        Level level;
        level.step = recipe.lods[i];
        for (size_t k = 0; k + groups.size() < out.surfaces.size(); ++k) {
            const Surface &full = out.surfaces[k];
            Surface s;
            s.name = full.name;
            s.mesh = coarser_by(full.mesh, level.step.ratio);
            carry_morphs(full.mesh, s.mesh);
            level.surfaces.push_back(std::move(s));
        }
        for (const auto &entry : groups) level.surfaces.push_back(group_surface(entry.second, i + 1, level.step.ratio));
        out.lods.push_back(std::move(level));
    }
}

} // namespace

bool assemble(const Recipe &recipe, std::vector<Piece> &pieces, Model &out, std::string *err) {
    if (!skin_pieces(recipe, pieces, err)) return false;
    if (recipe.skeleton.empty()) out.shared_planes = settle_planes(pieces);
    check_parts(pieces, out);
    // Bodies with a skeleton grow into each other on purpose (wing into back, neck into collar).
    if (recipe.skeleton.empty()) check_layers(pieces, out);
    TriMesh everything;
    for (const Piece &p : pieces)
        /* glass darkens nothing behind it; fur would blacken the skin it lies on */
        if (p.material->transparency <= 0 && !p.fur && p.shades && p.in_level(0)) append(everything, p.low);
    const Bvh occluders(everything);
    if (!baked_surface(recipe, pieces, occluders, out, err)) return false;
    worn_surfaces(recipe, pieces, occluders, out);
    const Groups groups = unbaked_groups(pieces, recipe.lods.size() + 1);
    if (!unbaked_surfaces(recipe, groups, out, err)) return false;
    build_lods(recipe, groups, out);
    return true;
}

} // namespace daimodel
