#include "model.hpp"

#include "answer.hpp"
#include "model_read.hpp"

#include "../modelling/check.hpp"
#include "../modelling/levels.hpp"

#include <algorithm>
#include <cmath>
#include <list>

namespace daiasset {

namespace {

using daimodel::TriMesh;
using daimodel::V3;

const double LEVELS[] = { 0.35, 0.1, 0.025 };      /* of the finest level's triangles */
const size_t FEWEST_IN_A_LEVEL = 300;              /* of the whole model: fewer save nothing and fall apart */
/* A thin trunk under a cloud of needles needs these before the shares count. */
const size_t KEPT_PER_SURFACE = 600, FEWEST_IN_A_SURFACE = 12;
/* A closed body has no open edges, a leaf has about one per triangle. */
const double SHEET_SHARE = 0.25;
/* A tree reduced further than this has gaps in its crown. */
const double MOST_REDUCED = 20;

struct Part { int material; bool sheet; TriMesh mesh; };

size_t count(const std::vector<Part> &parts) {
    size_t sum = 0;
    for (const Part &p : parts) sum += p.mesh.triangle_count();
    return sum;
}

/* `of_finest` is what the level is of the finest one, `ratio` of `mesh`. */
TriMesh reduced(const TriMesh &mesh, double ratio, double of_finest) {
    const double fewest = std::max((double)FEWEST_IN_A_SURFACE, (double)std::min(mesh.triangle_count(), KEPT_PER_SURFACE) * of_finest);
    const size_t target = (size_t)std::llround(std::max(fewest, (double)mesh.triangle_count() * ratio));
    return target >= mesh.triangle_count() ? mesh : daimodel::coarser(mesh, target);
}

bool is_sheet(const TriMesh &mesh) {
    return (double)daimodel::check_mesh(mesh).open_edges > SHEET_SHARE * (double)mesh.triangle_count();
}

/* The engine draws front faces only, so a leaf gets a back of its own. */
void add_back(TriMesh &mesh) {
    TriMesh back = mesh;
    for (V3 &n : back.nrm) n = daimodel::mul(n, -1);
    for (size_t t = 0; t + 2 < back.idx.size(); t += 3) std::swap(back.idx[t + 1], back.idx[t + 2]);
    daimodel::append(mesh, back);
}

/* Reducing comes first: it would take the two sides of a leaf for a fin. */
std::vector<std::vector<Part>> levels_of(const ModelObject &object, const ImportedModel &model, size_t budget) {
    std::vector<std::vector<Part>> levels(1);
    size_t total = 0;                                   /* as drawn, both sides of a sheet */
    for (const ModelSurface &s : object.surfaces) {
        const bool cut_out = s.material >= 0 && model.materials[(size_t)s.material].alpha_cutoff > 0;
        levels[0].push_back({ s.material, cut_out || is_sheet(s.mesh), s.mesh });
        total += s.mesh.triangle_count() * (levels[0].back().sheet ? 2 : 1);
    }
    const double share = (double)budget / (double)std::max<size_t>(1, total);
    for (Part &p : levels[0]) if (share < 1) p.mesh = reduced(p.mesh, share, 1);
    for (const double ratio : LEVELS) {
        if ((double)count(levels[0]) * ratio < (double)FEWEST_IN_A_LEVEL) break;
        std::vector<Part> level;
        for (const Part &p : levels[0]) level.push_back({ p.material, p.sheet, reduced(p.mesh, ratio, ratio) });
        levels.push_back(std::move(level));
    }
    for (std::vector<Part> &level : levels)
        for (Part &p : level) if (p.sheet) add_back(p.mesh);
    return levels;
}

std::vector<dai_vertex> vertices_of(const TriMesh &m) {
    std::vector<dai_vertex> out(m.pos.size());
    for (size_t i = 0; i < out.size(); ++i) {
        out[i] = dai_vertex{};
        out[i].position = dai_vec3{ (float)m.pos[i].x, (float)m.pos[i].y, (float)m.pos[i].z };
        out[i].normal = dai_vec3{ (float)m.nrm[i].x, (float)m.nrm[i].y, (float)m.nrm[i].z };
        out[i].u = m.uv[i][0];
        out[i].v = m.uv[i][1];
    }
    return out;
}

/* Copies a material and the pictures it needs, so that a piece of a collection
 * does not carry those of the others. */
int add_material(const ImportedModel &model, int index, std::vector<int> &placed, daigltf::Scene &scene) {
    if (index < 0) return -1;
    daigltf::Material m = model.materials[(size_t)index];
    for (int *image : { &m.base_image, &m.orm_image, &m.normal_image, &m.emissive_image }) {
        if (*image < 0) continue;
        int &place = placed[(size_t)*image];
        if (place < 0) {
            place = (int)scene.images.size();
            scene.images.push_back(model.pictures[(size_t)*image]);
        }
        *image = place;
    }
    scene.materials.push_back(m);
    return (int)scene.materials.size() - 1;
}

Bytes glb_of(const std::string &name, const std::vector<std::vector<Part>> &levels, const ImportedModel &model) {
    daigltf::Scene scene;
    std::list<std::vector<dai_vertex>> vertices;       /* the scene only points at them */
    std::vector<int> placed(model.pictures.size(), -1), materials;
    for (const Part &p : levels[0]) materials.push_back(add_material(model, p.material, placed, scene));
    for (const std::vector<Part> &level : levels) {
        daigltf::Mesh mesh;
        mesh.name = name;
        for (size_t i = 0; i < level.size(); ++i) {
            vertices.push_back(vertices_of(level[i].mesh));
            daigltf::Primitive p;
            p.vertices = vertices.back().data();
            p.vertex_count = (uint32_t)vertices.back().size();
            p.indices = level[i].mesh.idx.data();
            p.index_count = (uint32_t)level[i].mesh.idx.size();
            p.material = materials[i];
            p.uv = true;
            mesh.primitives.push_back(p);
        }
        daigltf::Node node;
        node.name = name;
        node.mesh = (int)scene.meshes.size();
        scene.meshes.push_back(mesh);
        scene.nodes.push_back(node);
        if (scene.nodes.size() == 1) continue;
        scene.nodes[0].lods.push_back((int)scene.nodes.size() - 1);
        scene.nodes[0].lod_screen.push_back((float)(LEVELS[scene.nodes.size() - 2] * daimodel::kScreenPerRatio));
    }
    return daigltf::glb_bytes(scene);
}

ModelReport report_of(const std::string &file, const std::vector<std::vector<Part>> &levels) {
    ModelReport report;
    report.file = file;
    TriMesh all;
    for (const Part &p : levels[0]) all.pos.insert(all.pos.end(), p.mesh.pos.begin(), p.mesh.pos.end());
    V3 lo, hi;
    daimodel::bounds(all, &lo, &hi);
    const V3 size = daimodel::sub(hi, lo);
    report.size_m[0] = size.x; report.size_m[1] = size.y; report.size_m[2] = size.z;
    for (const std::vector<Part> &level : levels) report.triangles.push_back(count(level));
    return report;
}

} // namespace

bool make_model(const Asset &asset, size_t triangles, std::vector<File> *files, std::vector<ModelReport> *reports,
                std::vector<std::string> *warnings, std::string *why) {
    ImportedModel model;
    if (!read_model(asset.model, &model, why)) { *why = asset.id + ": " + *why; return false; }
    *warnings = model.warnings;
    for (const ModelObject &object : model.objects) {
        const std::string name = asset.id + (object.variant.empty() ? "" : "_" + object.variant);
        if (!id_is_valid(name)) return fail(why, "the source calls a piece '" + object.variant + "', which is no file name");
        size_t total = 0;
        for (const ModelSurface &s : object.surfaces) total += s.mesh.triangle_count();
        if ((double)total > MOST_REDUCED * (double)triangles)
            warnings->push_back(name + " has " + std::to_string(total) + " triangles at the source, give it more than " + std::to_string(triangles));
        const std::vector<std::vector<Part>> levels = levels_of(object, model, triangles);
        reports->push_back(report_of(name + ".glb", levels));
        files->push_back({ name + ".glb", glb_of(name, levels, model) });
    }
    return true;
}

} // namespace daiasset
