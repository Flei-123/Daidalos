// Turns pieces into draw calls: skin weights, one baked atlas for everything
// with a procedural material, ramp textures for gradient materials, LODs.
#include "asset.hpp"

#include "cutout.hpp"
#include "levels.hpp"
#include "ramp.hpp"
#include "skin.hpp"
#include "unwrap.hpp"

#include <algorithm>
#include <cmath>
#include <memory>

namespace daimodel {

namespace {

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

bool skin_pieces(const Recipe &recipe, std::vector<Piece> &pieces, std::string *err) {
    for (size_t i = 0; i < pieces.size(); ++i) {
        TriMesh &m = pieces[i].low;
        if (recipe.skeleton.empty()) { m.skin.clear(); continue; }
        if (m.skin.empty()) bind_skin(m, recipe.skeleton, pieces[i].bind, pieces[i].soften);
        if (!follow_leaders(pieces, i, m, err)) return false;
        if (pieces[i].fur) stiffen_bodies(m);
    }
    return true;
}

void check_parts(const std::vector<Piece> &pieces, Model &out) {
    for (size_t i = 0; i < pieces.size();) {
        TriMesh merged;
        PartReport report;
        report.name = pieces[i].part;
        for (; i < pieces.size() && pieces[i].part == report.name; ++i) {
            append(merged, pieces[i].low);
            report.high_triangles += pieces[i].high.triangle_count();
        }
        merged.uv.clear();   /* generator UVs are not the final mapping */
        report.check = check_mesh(merged);
        out.parts.push_back(report);
    }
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
    }
    if (sources.empty()) return true;
    if (!unwrap(surface.mesh, recipe.texture_size, err)) return false;
    BakeInput in;
    in.low = &surface.mesh;
    in.source_of = &source_of;
    in.sources = &sources;
    in.occluders = &occluders;
    in.size = recipe.texture_size;
    in.ao_rays = recipe.ao_rays;
    surface.maps = bake(in);
    out.surfaces.push_back(std::move(surface));
    return true;
}

bool own_surface(const Recipe &recipe, const Material &m, TriMesh &&mesh, Surface &out, std::string *err) {
    out.name = m.name;
    out.mesh = std::move(mesh);
    out.roughness = m.roughness;
    out.metallic = m.metallic;
    out.emissive = m.emissive;
    out.transparency = m.transparency;
    out.translucency = m.translucency;
    if (!m.cutout) { out.maps = ramp_maps(m); return true; }
    out.cutoff = kCutoff;
    return photograph(recipe, m, out.maps, err);
}

/* Gradients and cutouts: one draw call per material. */
bool unbaked_surfaces(const Recipe &recipe, const std::vector<Piece> &pieces, Model &out, std::string *err) {
    std::map<std::string, std::pair<const Material *, TriMesh>> groups;
    for (const Piece &p : pieces) {
        if (p.material->baked()) continue;
        auto &group = groups[p.material->name];
        group.first = p.material;
        append(group.second, with_ramp_uv(p.low, *p.material));
    }
    for (auto &entry : groups) {
        Surface s;
        if (!own_surface(recipe, *entry.second.first, std::move(entry.second.second), s, err)) return false;
        out.surfaces.push_back(std::move(s));
    }
    return true;
}

void build_lods(const std::vector<double> &ratios, Model &out) {
    for (double ratio : ratios) {
        Level level;
        level.ratio = ratio;
        for (const Surface &full : out.surfaces) {
            Surface s;
            s.name = full.name;
            const size_t target = std::max<size_t>(4, std::llround(full.mesh.triangle_count() * ratio));
            s.mesh = coarser(full.mesh, target);
            level.surfaces.push_back(std::move(s));
        }
        out.lods.push_back(std::move(level));
    }
}

} // namespace

bool assemble(const Recipe &recipe, std::vector<Piece> &pieces, Model &out, std::string *err) {
    if (!skin_pieces(recipe, pieces, err)) return false;
    check_parts(pieces, out);
    TriMesh everything;
    for (const Piece &p : pieces)
        /* glass darkens nothing behind it; fur would blacken the skin it lies on */
        if (p.material->transparency <= 0 && !p.fur && p.shades) append(everything, p.low);
    const Bvh occluders(everything);
    if (!baked_surface(recipe, pieces, occluders, out, err)) return false;
    if (!unbaked_surfaces(recipe, pieces, out, err)) return false;
    build_lods(recipe.lod_ratios, out);
    return true;
}

} // namespace daimodel
