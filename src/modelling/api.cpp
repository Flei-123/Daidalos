#include "dai_modelling.h"

#include "asset.hpp"
#include "dai_gltf.h"
#include "json_write.hpp"
#include "../human/credits.hpp"

#include <cstdio>
#include <cstdlib>

using namespace daimodel;

namespace {

dai_result failed(dai_result code, const std::string &what, char *err, size_t err_len) {
    if (err && err_len) std::snprintf(err, err_len, "%s", what.c_str());
    return code;
}

char *duplicate(const std::string &s) {
    char *out = static_cast<char *>(std::malloc(s.size() + 1));
    if (out) std::memcpy(out, s.c_str(), s.size() + 1);
    return out;
}

bool read_file(const char *path, std::vector<uint8_t> &out) {
    FILE *f = std::fopen(path, "rb");
    if (!f) return false;
    uint8_t chunk[65536];
    size_t n;
    while ((n = std::fread(chunk, 1, sizeof(chunk), f)) > 0) out.insert(out.end(), chunk, chunk + n);
    const bool ok = !std::ferror(f);
    std::fclose(f);
    return ok;
}

TriMesh from_geometry(const dai_mesh_data &d) {
    TriMesh m;
    for (uint32_t v = 0; v < d.vertex_count; ++v) {
        const dai_vertex &x = d.vertices[v];
        m.pos.push_back(v3(x.position.x, x.position.y, x.position.z));
        m.uv.push_back(Uv{ { x.u, x.v } });
    }
    m.idx.assign(d.indices, d.indices + d.index_count);
    bool mapped = false;
    for (const Uv &u : m.uv) mapped = mapped || u[0] != 0 || u[1] != 0;
    if (!mapped) m.uv.clear();
    return m;
}

} // namespace

extern "C" dai_result dai_modelling_build(const char *recipe, size_t recipe_len, const char *base_dir,
                                          const char *out_glb, char **report, char *err, size_t err_len) {
    if (!recipe || !out_glb) return failed(DAI_ERR_INVALID_ARG, "recipe and output path are required", err, err_len);
    daijson::Document doc;
    std::string error;
    if (!doc.parse(recipe, recipe_len, &error))
        return failed(DAI_ERR_INVALID_ARG, "recipe: " + error, err, err_len);
    Model model;
    if (!build_model(*doc.root(), base_dir ? base_dir : "", model, &error)) return failed(DAI_ERR_INVALID_ARG, error, err, err_len);
    if (!export_model(model, out_glb, &error)) return failed(DAI_ERR_FILE, error, err, err_len);
    if (!daihuman::credit(model.origin.archives, out_glb, &error)) return failed(DAI_ERR_FILE, error, err, err_len);
    if (report) *report = duplicate(report_json(model));
    return DAI_OK;
}

extern "C" dai_result dai_modelling_check_file(const char *glb_path, char **report, char *err, size_t err_len) {
    if (!glb_path || !report) return failed(DAI_ERR_INVALID_ARG, "path and report are required", err, err_len);
    std::vector<uint8_t> bytes;
    if (!read_file(glb_path, bytes)) return failed(DAI_ERR_FILE, "cannot read the file", err, err_len);
    char reason[256] = { 0 };
    const uint32_t count = dai_gltf_read_geometry(bytes.data(), bytes.size(), nullptr, 0, reason, sizeof(reason));
    if (!count) return failed(DAI_ERR_FILE, reason[0] ? reason : "no triangles in the file", err, err_len);
    std::vector<dai_mesh_data> meshes(count);
    dai_gltf_read_geometry(bytes.data(), bytes.size(), meshes.data(), count, reason, sizeof(reason));
    std::string out = "{\"meshes\":[";
    for (uint32_t i = 0; i < count; ++i) {
        out += (i ? "," : "") + std::string("{\"name\":") + json_string(meshes[i].name) +
               ",\"check\":" + to_json(check_mesh(from_geometry(meshes[i]))) + "}";
    }
    dai_gltf_free_geometry(meshes.data(), count);
    *report = duplicate(out + "]}");
    return DAI_OK;
}

extern "C" void dai_modelling_free(char *report) { std::free(report); }
