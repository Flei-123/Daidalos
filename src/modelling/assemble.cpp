// Turns pieces into draw calls: skin weights, one baked atlas for everything
// with a procedural material, ramp textures for gradient materials, LODs.
#include "asset.hpp"

#include "simplify.hpp"
#include "skin.hpp"
#include "thin_out.hpp"
#include "unwrap.hpp"

#include <algorithm>
#include <cmath>
#include <memory>

namespace daimodel {

namespace {

const int kRampWidth = 16, kRampHeight = 64;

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
        if (m.skin.empty()) bind_skin(m, recipe.skeleton, pieces[i].bind);
        if (!follow_leaders(pieces, i, m, err)) return false;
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
        if (!p.material->gradient.empty()) continue;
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

/* u varies the brightness from element to element, v runs through the stops. */
Maps ramp(const Material &m) {
    Maps maps;
    maps.size = kRampHeight;
    const size_t stops = m.gradient.size();
    for (int y = 0; y < kRampHeight; ++y)
        for (int x = 0; x < kRampHeight; ++x) {
            const double v = (y + 0.5) / kRampHeight * (stops - 1);
            const size_t i = std::min(stops - 1, static_cast<size_t>(v));
            const V3 c = lerp(m.gradient[i], m.gradient[std::min(stops - 1, i + 1)], v - i);
            const double shade = 0.7 + 0.6 * ((x / (kRampHeight / kRampWidth)) + 0.5) / kRampWidth;
            for (double channel : { c.x * shade, c.y * shade, c.z * shade })
                maps.base.push_back(static_cast<uint8_t>(std::max(0.0, std::min(1.0, channel)) * 255 + 0.5));
            maps.base.push_back(255);
        }
    return maps;
}

/* From the low to the high end of the piece: a lamp shade, a chimney. */
void ramp_along(int axis, TriMesh &m) {
    V3 lo, hi;
    bounds(m, &lo, &hi);
    auto at = [axis](V3 p) { return axis == 0 ? p.x : axis == 1 ? p.y : p.z; };
    const double from = at(lo), length = std::max(1e-9, at(hi) - from);
    m.uv.clear();
    for (V3 p : m.pos) m.uv.push_back(Uv{ { 0.5f, static_cast<float>((at(p) - from) / length) } });
}

void gradient_surfaces(const std::vector<Piece> &pieces, Model &out) {
    std::map<std::string, std::pair<const Material *, TriMesh>> groups;
    for (const Piece &p : pieces) {
        if (p.material->gradient.empty()) continue;
        auto &group = groups[p.material->name];
        group.first = p.material;
        TriMesh mesh = p.low;
        if (p.material->ramp_axis >= 0) ramp_along(p.material->ramp_axis, mesh);
        if (mesh.uv.empty()) mesh.uv.assign(mesh.pos.size(), Uv{ { 0.5f, 0.5f } });
        append(group.second, mesh);
    }
    for (auto &entry : groups) {
        Surface s;
        s.name = entry.first;
        s.mesh = std::move(entry.second.second);
        const Material &m = *entry.second.first;
        s.maps = ramp(m);
        s.roughness = m.roughness;
        s.metallic = m.metallic;
        s.emissive = m.emissive;
        s.transparency = m.transparency;
        out.surfaces.push_back(std::move(s));
    }
}

/* Collapsing edges cannot shrink a cloud of needles, that one is thinned out.
 * Elsewhere whole tiny pieces are dropped when the budget is missed, with a
 * tight error so that the model itself stays. */
TriMesh level_of(const TriMesh &full, size_t target) {
    if (is_cloud(full)) return thin_out(full, target);
    TriMesh reduced = simplify(full, target);
    if (reduced.triangle_count() > target * 3 / 2) reduced = simplify(reduced, target, true);
    return reduced;
}

void build_lods(const std::vector<double> &ratios, Model &out) {
    for (double ratio : ratios) {
        Level level;
        level.ratio = ratio;
        for (const Surface &full : out.surfaces) {
            Surface s;
            s.name = full.name;
            const size_t target = std::max<size_t>(4, std::llround(full.mesh.triangle_count() * ratio));
            s.mesh = level_of(full.mesh, target);
            /* A surface without triangles is drawn as a stand-in cube. */
            if (!s.mesh.triangle_count()) s.mesh = full.mesh;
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
        if (p.material->transparency <= 0) append(everything, p.low);     /* glass darkens nothing behind it */
    const Bvh occluders(everything);
    if (!baked_surface(recipe, pieces, occluders, out, err)) return false;
    gradient_surfaces(pieces, out);
    build_lods(recipe.lod_ratios, out);
    return true;
}

} // namespace daimodel
