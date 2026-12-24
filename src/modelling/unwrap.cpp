#include "unwrap.hpp"

#include "xatlas.h"

#include <cmath>

namespace daimodel {

namespace {

const double kFill = 0.62;   /* share of the atlas charts usually cover */
const uint32_t kPadding = 3;

double surface_area(const TriMesh &m) {
    double a = 0;
    for (size_t t = 0; t < m.triangle_count(); ++t) a += 0.5 * length(face_normal(m, t));
    return a;
}

/* Rebuilds the mesh from xatlas' vertex list (xref points at the original). */
TriMesh remapped(const TriMesh &m, const xatlas::Mesh &am, double scale) {
    TriMesh out;
    for (uint32_t i = 0; i < am.vertexCount; ++i) {
        const xatlas::Vertex &v = am.vertexArray[i];
        out.pos.push_back(m.pos[v.xref]);
        if (!m.nrm.empty()) out.nrm.push_back(m.nrm[v.xref]);
        if (!m.skin.empty()) out.skin.push_back(m.skin[v.xref]);
        out.uv.push_back(Uv{ { static_cast<float>(v.uv[0] * scale), static_cast<float>(v.uv[1] * scale) } });
    }
    out.idx.assign(am.indexArray, am.indexArray + am.indexCount);
    return out;
}

/* xatlas copies what it is given, so the arrays only live for the call. */
bool add_mesh(xatlas::Atlas *atlas, const TriMesh &m, std::string *err) {
    std::vector<float> pos, nrm;
    for (size_t i = 0; i < m.pos.size(); ++i) {
        pos.insert(pos.end(), { float(m.pos[i].x), float(m.pos[i].y), float(m.pos[i].z) });
        if (!m.nrm.empty()) nrm.insert(nrm.end(), { float(m.nrm[i].x), float(m.nrm[i].y), float(m.nrm[i].z) });
    }
    xatlas::MeshDecl decl;
    decl.vertexCount = static_cast<uint32_t>(m.pos.size());
    decl.vertexPositionData = pos.data();
    decl.vertexPositionStride = 3 * sizeof(float);
    if (!nrm.empty()) {
        decl.vertexNormalData = nrm.data();
        decl.vertexNormalStride = 3 * sizeof(float);
    }
    decl.indexCount = static_cast<uint32_t>(m.idx.size());
    decl.indexData = m.idx.data();
    decl.indexFormat = xatlas::IndexFormat::UInt32;
    const xatlas::AddMeshError code = xatlas::AddMesh(atlas, decl);
    if (code != xatlas::AddMeshError::Success && err) *err = std::string("unwrap: ") + xatlas::StringForEnum(code);
    return code == xatlas::AddMeshError::Success;
}

/* Charts of every mesh added so far, side by side in one square-ish atlas. */
bool generate(xatlas::Atlas *atlas, double texels_per_unit, uint32_t padding, std::string *err) {
    xatlas::ChartOptions charts;
    charts.maxCost = 3.0f;       /* fewer, larger charts: less padding waste */
    xatlas::PackOptions pack;
    pack.padding = padding;
    pack.texelsPerUnit = static_cast<float>(texels_per_unit);
    xatlas::Generate(atlas, charts, pack);
    const bool ok = atlas->width && atlas->height;
    if (!ok && err) *err = "unwrap: xatlas produced no atlas";
    return ok;
}

struct AtlasOwner {
    xatlas::Atlas *atlas = xatlas::Create();
    ~AtlasOwner() { xatlas::Destroy(atlas); }
};

} // namespace

bool unwrap(TriMesh &m, int resolution, std::string *err) {
    AtlasOwner own;
    const double area = surface_area(m);
    if (!add_mesh(own.atlas, m, err) ||
        !generate(own.atlas, resolution * std::sqrt(kFill / (area > 0 ? area : 1)), kPadding, err)) return false;
    const xatlas::Mesh &made = own.atlas->meshes[0];
    if (made.indexCount != m.idx.size()) {
        if (err) *err = "unwrap: xatlas lost triangles";
        return false;
    }
    m = remapped(m, made, 1.0 / std::max(own.atlas->width, own.atlas->height));
    return true;
}

bool unwrap_levels(const std::vector<TriMesh> &levels, double texels_per_unit, uint32_t padding,
                   LevelCharts *out, std::string *err) {
    AtlasOwner own;
    for (const TriMesh &m : levels)
        if (!add_mesh(own.atlas, m, err)) return false;
    if (!generate(own.atlas, texels_per_unit, padding, err)) return false;
    out->width = own.atlas->width;
    out->height = own.atlas->height;
    out->levels.assign(levels.size(), {});
    for (size_t l = 0; l < levels.size(); ++l) {
        const xatlas::Mesh &made = own.atlas->meshes[l];
        if (made.indexCount != levels[l].idx.size()) {
            if (err) *err = "unwrap: xatlas lost triangles";
            return false;
        }
        ChartedLevel &level = out->levels[l];
        for (uint32_t i = 0; i < made.vertexCount; ++i) {
            level.source.push_back(made.vertexArray[i].xref);
            level.texel.push_back(Uv{ { made.vertexArray[i].uv[0], made.vertexArray[i].uv[1] } });
        }
        level.idx.assign(made.indexArray, made.indexArray + made.indexCount);
    }
    return true;
}

} // namespace daimodel
